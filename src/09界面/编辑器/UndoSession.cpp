// 20261025 ZJH P2-b 方案级撤销栈（见头文件）
#include "UndoSession.h"

#include "Audit.h"               // foundation::Audit：撤销 / 重做留痕
#include "AtomicFile.h"          // foundation::writeFileAtomic：P2-b2 文件快照写回
#include "SolutionInterface.h"   // vision::kWsTabsKey：工作区页签不进栈

#include <QCoreApplication>   // 界面文字翻译
#include <QCryptographicHash>  // 20261025 ZJH P2-b4a 评审 5：大文件按内容哈希落临时目录
#include <QDir>
#include <QTemporaryDir>      // 20261025 ZJH P2-b4a 评审 5：会话的临时目录（进程退出时删掉）
#include <QFile>              // 20261025 ZJH P2-b2：文件快照
#include <QFileInfo>          // 20261025 ZJH 评审 2：告警里说文件名
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include <chrono>   // 20261025 ZJH 合并用的单调钟

namespace quartz::ui {

namespace {
// 20261025 ZJH P2-b4a 评审 5：大文件的字节落临时目录——栈按条数（200）不按字节，十几 MB 的参考图存在内存里几十步就上 GB。
// 门槛以下（配方 JSON、掩模区域）照旧放内存
constexpr qsizetype kBlobMinBytes = 256 * 1024;
// 20261031 ZJH 会话共用的临时目录，第一次用时才建
QTemporaryDir& blobDir() {
    static QTemporaryDir s_dir(QDir::tempPath() + QStringLiteral("/quartz-undo-XXXXXX"));   // 20261025 ZJH 进程内一份，退出时整个删掉
    return s_dir;  // 20261031 ZJH 返回这一份临时目录
}
// 20261025 ZJH 够大就落盘（文件名 = 内容的 SHA-1：同内容只存一份），*pBa 清空、*pBlob 记名字；落不下去留在内存里
void spillBlob(QByteArray* pBa, QString* pBlob) {
    if (pBa->size() < kBlobMinBytes || !blobDir().isValid()) return;  // 20261031 ZJH 不够大或临时目录不可用：留在内存
    // 20261031 ZJH 文件名取内容的 SHA-1 十六进制串
    const QString strName = QString::fromLatin1(QCryptographicHash::hash(*pBa, QCryptographicHash::Sha1).toHex());
    const QString strPath = blobDir().filePath(strName);              // 20261031 ZJH 落盘的完整路径
    if (!QFileInfo::exists(strPath)) {  // 20261031 ZJH 同内容的还没落过才写
        QString strErr;                 // 20261031 ZJH 写盘的错误说明
        if (!foundation::writeFileAtomic(strPath, *pBa, false, &strErr)) return;   // 20261025 ZJH 写不下去：留在内存
    }
    *pBlob = strName;                   // 20261031 ZJH 记下落盘的名字
    pBa->clear();                       // 20261031 ZJH 内存里那份清掉
}
}   // namespace

namespace {
// 20261025 ZJH 方案 JSON 去掉各节点的工作区页签（不进栈：比较时不算、还原时保留此刻的）
QJsonObject withoutWsTabs(QJsonObject o) {
    QJsonArray arrSt = o.value(QStringLiteral("stations")).toArray();  // 20261031 ZJH 方案里的工位数组
    for (int i = 0; i < arrSt.size(); ++i) {  // 20261031 ZJH 逐个工位看
        QJsonObject oSt = arrSt.at(i).toObject();                      // 20261031 ZJH 这个工位的对象
        QJsonObject oFlow = oSt.value(QStringLiteral("flow")).toObject();  // 20261031 ZJH 这个工位的流程
        QJsonArray arrNodes = oFlow.value(QStringLiteral("nodes")).toArray();  // 20261031 ZJH 流程里的节点数组
        bool bAny = false;   // 20261025 ZJH 这个工位有没有节点带页签
        for (int j = 0; j < arrNodes.size(); ++j) {                        // 20261031 ZJH 逐个节点看
            QJsonObject oNode = arrNodes.at(j).toObject();                 // 20261031 ZJH 这个节点的对象
            if (!oNode.contains(QLatin1String(vision::kWsTabsKey))) continue;  // 20261031 ZJH 没带页签的跳过
            oNode.remove(QLatin1String(vision::kWsTabsKey));                   // 20261031 ZJH 去掉页签
            arrNodes[j] = oNode;  // 20261031 ZJH 改过的节点写回数组
            bAny = true;          // 20261031 ZJH 记下这个工位有改动
        }
        if (!bAny) continue;      // 20261031 ZJH 这个工位没改动就不用写回
        oFlow.insert(QStringLiteral("nodes"), arrNodes);  // 20261031 ZJH 节点数组写回流程
        oSt.insert(QStringLiteral("flow"), oFlow);        // 20261031 ZJH 流程写回工位
        arrSt[i] = oSt;           // 20261031 ZJH 工位写回数组
    }
    if (o.contains(QStringLiteral("stations"))) o.insert(QStringLiteral("stations"), arrSt);  // 20261031 ZJH 原来有工位数组才写回，没有就不加这个键
    return o;                     // 20261031 ZJH 返回去掉页签的方案
}
// 20261025 ZJH 栈外写过、栈作废时说的那句（清栈的底栏提示与这一次撤 / 重做的原因同一句）
QString untouchedReason() {
    // 20261031 ZJH 说明方案在撤销记录之外被改过，撤销记录已作废
    return QCoreApplication::translate("quartz::ui::UndoSession", "方案在撤销记录之外被改过（PLC / 远程写参数、换型，或还不能撤销的调机动作），之前的撤销记录已作废");
}
}  // namespace

// ============================================================================
// SnapshotCommand
// ============================================================================

SnapshotCommand::SnapshotCommand(UndoSession& session, const QString& strText, QByteArray baBefore, QByteArray baAfter,
                                 const QString& strMergeKey, qint64 nAtMs, QVector<FileSnap> vecFiles)
    : QUndoCommand(strText), m_session(session), m_baBefore(std::move(baBefore)), m_baAfter(std::move(baAfter)),
      m_strMergeKey(strMergeKey), m_nAtMs(nAtMs), m_nGen(session.mergeGen()), m_vecFiles(std::move(vecFiles)) {}

// 20261031 ZJH 合并用的号：有合并键才参与合并
int SnapshotCommand::id() const {
    return m_strMergeKey.isEmpty() ? -1 : 0x5162;   // 20261025 ZJH -1 = 不合并（QUndoStack 的约定）；快照命令共用一个号，键在 mergeWith 里比
}

// 20261031 ZJH 合并后来的快照命令：同键、同合并代号、间隔 1 秒内且首尾相接才合，合完改回原样就作废
bool SnapshotCommand::mergeWith(const QUndoCommand* pOther) {
    const auto* pSnap = dynamic_cast<const SnapshotCommand*>(pOther);   // 20261025 ZJH 同号的只有快照命令，保险再认一次
    if (!pSnap || pSnap->m_strMergeKey != m_strMergeKey) return false;  // 20261025 ZJH 不同键：不合
    if (pSnap->m_nGen != m_nGen) return false;                          // 20261025 ZJH P2-b3：中间撤 / 重做过：不合
    if (pSnap->m_nAtMs - m_nAtMs > 1000 || pSnap->m_baBefore != m_baAfter) return false;   // 20261025 ZJH 隔了 1 s 以上 / 两条中间方案还被改过：不合
    m_baAfter = pSnap->m_baAfter;   // 20261025 ZJH 改后取新的那条
    m_nAtMs = pSnap->m_nAtMs;       // 20261025 ZJH 时刻跟着走（一直在拖就一直合）
    setText(pSnap->text());         // 20261031 ZJH 名字取新的那条
    if (m_baBefore == m_baAfter) setObsolete(true);   // 20261025 ZJH 改回去了：这一步没了（栈把它丢掉）
    return true;                    // 20261031 ZJH 合并成功
}

// 20261031 ZJH 撤销：先写回盘上文件的改前，再把方案从改后套回改前，套不成把文件写回改后
void SnapshotCommand::undo() {
    if (m_session.revertingFailedStep()) return;   // 20261025 ZJH 拨回没做成的那一步：不动
    // 20261025 ZJH P2-b4a：先写盘上文件、再套方案——方案里的训练计数一变，工位线程就按参考图 / 掩模重建，要读到的是写回之后的
    //（原来先套方案：重建可能读到还没写回的那一份）。评审 3 的要求照旧成立：套不成（栈会拨回原位）把文件写回去，一个字节不留
    if (!m_vecFiles.isEmpty() && !m_session.preflightStep(m_baAfter, m_baBefore)) return;   // 20261025 ZJH 读不了：不写文件
    m_session.applyFiles(m_vecFiles, true);         // 20261025 ZJH 盘上文件写回改前
    m_session.applyStep(m_baAfter, m_baBefore);     // 20261025 ZJH 改后 → 改前
    if (m_session.stepFailedSoFar()) m_session.applyFiles(m_vecFiles, false);   // 20261025 ZJH 套不成：文件写回改后
}

// 20261031 ZJH 重做：第一次不动，之后先写回文件的改后，再把方案从改前套到改后
void SnapshotCommand::redo() {
    if (m_bFirst) {   // 20261025 ZJH 推进栈那一下：改动已经做了
        m_bFirst = false;  // 20261031 ZJH 之后的重做才真正动手
        return;            // 20261031 ZJH 第一次推进栈：不动
    }
    if (m_session.revertingFailedStep()) return;   // 20261025 ZJH 拨回没做成的那一步：不动
    if (!m_vecFiles.isEmpty() && !m_session.preflightStep(m_baBefore, m_baAfter)) return;   // 20261025 ZJH 读不了：不写文件
    m_session.applyFiles(m_vecFiles, false);        // 20261025 ZJH P2-b4a：先写盘上文件（写回改后），理由同 undo
    m_session.applyStep(m_baBefore, m_baAfter);     // 20261025 ZJH 重做：改前 → 改后
    if (m_session.stepFailedSoFar()) m_session.applyFiles(m_vecFiles, true);   // 20261025 ZJH 套不成：文件写回改前
}

// ============================================================================
// ActionCommand
// ============================================================================

ActionCommand::ActionCommand(UndoSession& session, const QString& strText, ActionFn fnUndo, ActionFn fnRedo, const QString& strMergeKey, qint64 nAtMs)
    : QUndoCommand(strText), m_strMergeKey(strMergeKey), m_nAtMs(nAtMs), m_nGen(session.mergeGen()), m_session(session), m_fnUndo(std::move(fnUndo)), m_fnRedo(std::move(fnRedo)) {}

// 20261031 ZJH 合并用的号：有合并键才参与合并
int ActionCommand::id() const {
    return m_strMergeKey.isEmpty() ? -1 : 0x5163;   // 20261025 ZJH -1 = 不合并；反向命令共用一个号，键在 mergeWith 里比
}

// 20261031 ZJH 合并后来的反向命令：同键、同合并代号、间隔 1 秒内才合，撤销留这条的、重做取新的
bool ActionCommand::mergeWith(const QUndoCommand* pOther) {
    const auto* pAct = dynamic_cast<const ActionCommand*>(pOther);   // 20261025 ZJH 同号的只有反向命令
    if (!pAct || pAct->m_strMergeKey != m_strMergeKey) return false;  // 20261025 ZJH 不同键：不合
    if (pAct->m_nGen != m_nGen) return false;                         // 20261025 ZJH 中间撤 / 重做过：不合
    if (pAct->m_nAtMs - m_nAtMs > 1000) return false;                 // 20261025 ZJH 隔了 1 s 以上：不合
    m_fnRedo = pAct->m_fnRedo;   // 20261025 ZJH 重做取新的那条（撤销留这条的：回到连拖之前）
    m_nAtMs = pAct->m_nAtMs;     // 20261025 ZJH 一直在拖就一直合
    setText(pAct->text());       // 20261031 ZJH 名字取新的那条
    return true;                 // 20261031 ZJH 合并成功
}

// 20261031 ZJH 撤销：调撤销动作
void ActionCommand::undo() {
    if (m_session.revertingFailedStep()) return;   // 20261025 ZJH 拨回没做成的那一步：不动
    run(m_fnUndo);  // 20261031 ZJH 做一次撤销动作，结果报给会话
}

// 20261031 ZJH 重做：第一次不动，之后调重做动作
void ActionCommand::redo() {
    if (m_bFirst) {   // 20261025 ZJH 推进栈那一下：动作已经做了
        m_bFirst = false;  // 20261031 ZJH 之后的重做才真正动手
        return;            // 20261031 ZJH 第一次推进栈：不动
    }
    if (m_session.revertingFailedStep()) return;  // 20261031 ZJH 拨回没做成的那一步：不动
    run(m_fnRedo);         // 20261031 ZJH 做一次重做动作，结果报给会话
}

// 20261031 ZJH 做一次动作：没做成就报失败，做成了有告警就报告警
void ActionCommand::run(const ActionFn& fn) {
    QString strWhy;   // 20261025 ZJH 没做成的原因 / 做成了的告警
    if (!fn || !fn(&strWhy)) {  // 20261031 ZJH 没给动作或动作交回假：没做成
        // 20261031 ZJH 报没做成：没给原因就用通用说法
        m_session.noteStepFailed(strWhy.isEmpty() ? QCoreApplication::translate("quartz::ui::UndoSession", "这一步没能撤回 / 重做") : strWhy);
        return;                 // 20261031 ZJH 不再报告警
    }
    if (!strWhy.isEmpty()) m_session.noteStepProblem(strWhy);  // 20261031 ZJH 做成了但有告警就报告警
}

// ============================================================================
// UndoSession
// ============================================================================

UndoSession::UndoSession(vision::Solution& sol, QObject* pParent) : QObject(pParent), m_sol(sol) {
    m_stack.setUndoLimit(200);   // 20261025 ZJH P2b-1：上限 200 步（只能在栈空时设）
    connect(&m_stack, &QUndoStack::indexChanged, this, [this] { onIndexChanged(); });  // 20261031 ZJH 栈下标变了：给新命令记工位、认方案
    connect(&m_stack, &QUndoStack::canUndoChanged, this, &UndoSession::changed);       // 20261031 ZJH 能否撤销变了：通知顶栏按钮
    connect(&m_stack, &QUndoStack::canRedoChanged, this, &UndoSession::changed);       // 20261031 ZJH 能否重做变了：通知顶栏按钮
    acknowledge();   // 20261025 ZJH 从此刻的方案开始
}

// 20261031 ZJH 析构：先断开栈的信号
UndoSession::~UndoSession() {
    m_stack.disconnect(this);   // 20261025 ZJH 栈析构清栈时发的信号别再进来（m_mapStation 那些成员先析构）
}

// 20261031 ZJH 方案此刻的紧凑 JSON，去掉工作区页签
QByteArray UndoSession::currentSnapshot() const {
    return QJsonDocument(withoutWsTabs(m_sol.toJson())).toJson(QJsonDocument::Compact);   // 20261025 ZJH 紧凑 JSON、去掉页签
}

// 20261031 ZJH 认下此刻的方案
void UndoSession::acknowledge() {
    m_baAck = currentSnapshot();   // 20261025 ZJH 认得的方案 = 此刻
}

// 20261031 ZJH 方案还是上次认得的那份吗：不是就清栈并交回假
bool UndoSession::checkUntouched() {
    if (currentSnapshot() == m_baAck) return true;   // 20261025 ZJH 还是认得的那份
    // 20261025 ZJH P2b-4：期间有栈外的写入——撤销会把它悄悄撤掉，栈作废
    clear(untouchedReason());
    return false;  // 20261031 ZJH 栈外写过，栈已作废
}

// 20261031 ZJH 清栈：撤或重做执行中就推迟，否则清掉栈与旁表、重新认方案并通知
void UndoSession::clear(const QString& strReason) {
    if (m_bStepping) {   // 20261025 ZJH 评审 1：撤 / 重做那一条命令还在执行（它的还原里重铺、丢了草稿）：做完再清
        m_bClearPending = true;  // 20261031 ZJH 记下有人要清栈
        if (m_strPendingReason.isEmpty()) m_strPendingReason = strReason;   // 20261025 ZJH 第一个原因
        return;                  // 20261031 ZJH 推迟到这一步做完再清
    }
    ++m_nClearGen;                           // 20261025 ZJH 清过一次（step 切工位前后比）
    m_strLastClearReason = strReason;        // 20261031 ZJH 记下这次清栈的原因
    const bool bHad = m_stack.count() > 0;   // 20261025 ZJH 原来有没有东西
    const bool bWasBusy = m_bBusy;           // 20261025 ZJH 评审 1：保存外层的忙标志（不在这里把它写成假）
    m_bBusy = true;                          // 20261025 ZJH 清栈时下标变化不当成新命令
    m_stack.clear();  // 20261031 ZJH 清掉整个栈
    m_bBusy = bWasBusy;                      // 20261031 ZJH 恢复外层的忙标志
    m_mapStation.clear();                    // 20261031 ZJH 工位旁表一并清掉
    noteTop();       // 20261025 ZJH 栈空了
    acknowledge();   // 20261025 ZJH 从此刻重新开始
    if (bHad && !strReason.isEmpty()) emit cleared(strReason);  // 20261031 ZJH 原来有东西且给了原因，才通知底栏说一句
    emit changed();  // 20261031 ZJH 通知顶栏按钮
}

// 20261031 ZJH 栈下标变了：清掉旁表里已出栈的条目，给新来的栈顶记工位，再认方案
void UndoSession::onIndexChanged() {
    if (m_bBusy) return;   // 20261025 ZJH 本类自己撤 / 重做 / 清栈：不是新命令
    // 20261025 ZJH 清掉已经不在栈里的（推进来时会删掉重做尾巴：那些命令已经析构，地址可能被新命令复用）
    QSet<const QUndoCommand*> setLive;
    for (int i = 0; i < m_stack.count(); ++i) setLive.insert(m_stack.command(i));  // 20261031 ZJH 收集此刻还在栈里的命令
    for (auto it = m_mapStation.begin(); it != m_mapStation.end();) {              // 20261031 ZJH 逐条看旁表
        if (setLive.contains(it.key())) ++it;  // 20261031 ZJH 还在栈里就留着
        else it = m_mapStation.erase(it);      // 20261031 ZJH 已出栈就删掉这一条
    }
    // 20261025 ZJH 栈顶是新来的（下标升了 = 推进来 / 宏收尾；下标没变、栈顶换了人 = 推到上限时最老的一条被挤掉）：记下此刻编辑器的工位，**覆盖**旧条目——
    // QUndoStack 删重做尾巴时不一定发信号（推一条作废命令、命令第一次 redo 就作废），旁表里那些已析构命令的条目可能还没清掉，
    // 新命令落在同一地址上若只「没记过才记」就会继承旧工位；新命令一定以栈顶身份进来，这里覆盖就认不错。
    // 下标降了（编辑器自己直接撤了一条、合并后作废）不记：栈顶是老命令，保留它推的那一刻的工位
    const int nIndex = m_stack.index();
    const QUndoCommand* pTop = nIndex > 0 ? m_stack.command(nIndex - 1) : nullptr;  // 20261031 ZJH 此刻的栈顶命令，栈空为空
    if (pTop && (nIndex > m_nLastIndex || (nIndex == m_nLastIndex && pTop != m_pLastTop))) {  // 20261031 ZJH 下标升了，或下标没变但栈顶换了：栈顶是新来的
        // 20261025 ZJH P2-b2：结构动作 / 反向命令不认工位（空 = 撤之前不切）
        m_mapStation.insert(pTop, m_bNextUntagged || !m_fnCurrentStation ? QString() : m_fnCurrentStation());
    }
    noteTop();       // 20261031 ZJH 记下此刻的下标与栈顶
    acknowledge();   // 20261025 ZJH 推进来的命令已经做了（直写方案的那些）；草稿命令等编辑器同步完再认一次
    emit changed();  // 20261031 ZJH 通知顶栏按钮
}

// 20261031 ZJH 记下此刻的下标与栈顶，下次栈动时据此认新来的
void UndoSession::noteTop() {
    m_nLastIndex = m_stack.index();   // 20261025 ZJH 此刻的下标与栈顶
    m_pLastTop = m_nLastIndex > 0 ? m_stack.command(m_nLastIndex - 1) : nullptr;  // 20261031 ZJH 栈顶命令，栈空为空
}

// 20261031 ZJH 方案此刻的紧凑 JSON，带工作区页签
QByteArray UndoSession::stepSnapshot() const {
    return QJsonDocument(m_sol.toJson()).toJson(QJsonDocument::Compact);   // 20261025 ZJH 紧凑 JSON、带页签
}

// 20261031 ZJH 登记一个结构步：改前由宿主动手前取，改后是此刻，方案与文件都没变就不压
bool UndoSession::recordStep(const QString& strText, const QByteArray& baBefore, const QVector<FileSnap>& vecFiles, bool bTagStation) {
    const QByteArray baNow = stepSnapshot();                     // 20261025 ZJH 改后 = 此刻（带页签，同改前的取法）
    if (baNow == baBefore && vecFiles.isEmpty()) return false;   // 20261025 ZJH 什么都没变：不压
    m_bNextUntagged = !bTagStation;                              // 20261025 ZJH 结构动作不认工位；就地框选这类认（P2-b4a 评审 4）
    auto* pCmd = new SnapshotCommand(*this, strText, baBefore, baNow, QString(), 0, vecFiles);   // 20261025 ZJH 快照步（不合并）
    pCmd->setWithTabs(true);                                     // 20261025 ZJH P2-b4c：两份都是带页签的（amendTop 按同一种取法换改后）
    m_stack.push(pCmd);                                          // 20261025 ZJH 推进栈（第一次 redo 不动：已经做了）
    m_bNextUntagged = false;  // 20261031 ZJH 恢复成认工位
    return true;              // 20261031 ZJH 压了一步
}

// 20261031 ZJH 一步的后半截来晚了：栈顶还是那一步就把它的改后换成此刻并认下
bool UndoSession::amendTop(int nIndex, int nClearGen) {
    // 20261025 ZJH 那一步不在栈顶了（之后登记过一步、撤过、清过栈）：并不进去
    if (nIndex <= 0 || nClearGen != m_nClearGen || m_stack.index() != nIndex || m_stack.count() != nIndex) return false;
    auto* pCmd = dynamic_cast<SnapshotCommand*>(const_cast<QUndoCommand*>(m_stack.command(nIndex - 1)));   // 20261025 ZJH 只有快照步能换改后
    if (!pCmd) return false;                                    // 20261025 ZJH 反向命令 / 编辑器草稿命令：并不进去
    pCmd->amendAfter(pCmd->withTabs() ? stepSnapshot() : currentSnapshot());   // 20261025 ZJH 改后 = 此刻（同一种取法）
    acknowledge();                                              // 20261025 ZJH 这一笔是栈认得的
    return true;                                                // 20261025 ZJH 并进去了
}

// 20261031 ZJH 登记一个反向命令：动作已经做完，不认工位
bool UndoSession::recordAction(const QString& strText, ActionCommand::ActionFn fnUndo, ActionCommand::ActionFn fnRedo, const QString& strMergeKey) {
    m_bNextUntagged = true;   // 20261025 ZJH 不认工位
    // 20261031 ZJH 推进栈，第一次重做不动
    m_stack.push(new ActionCommand(*this, strText, std::move(fnUndo), std::move(fnRedo), strMergeKey, nowMs()));
    m_bNextUntagged = false;  // 20261031 ZJH 恢复成认工位
    return true;              // 20261031 ZJH 压了一步
}

// 20261031 ZJH 登记一个不碰方案的反向命令：推之前先核对认得的方案
bool UndoSession::recordNeutralAction(const QString& strText, ActionCommand::ActionFn fnUndo, ActionCommand::ActionFn fnRedo, const QString& strMergeKey) {
    checkUntouched();   // 20261025 ZJH 栈外写过：清栈（底栏说原因、从此刻重新认）；没写过：推完再认一次也还是这一份
    return recordAction(strText, std::move(fnUndo), std::move(fnRedo), strMergeKey);  // 20261031 ZJH 再按普通反向命令推
}

// 20261031 ZJH 合并用的时刻：有假钟用假钟，否则用单调钟
qint64 UndoSession::nowMs() const {
    // 20261025 ZJH 合并用的时刻：缺省单调钟（墙上时间会被对时拨动）
    return m_fnClock ? m_fnClock()
                     : std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// 20261031 ZJH 动手前读这些文件此刻的字节
QVector<FileSnap> UndoSession::captureFiles(const QStringList& lstPaths) {
    QVector<FileSnap> vec;                      // 20261031 ZJH 每个文件一份快照
    for (const QString& strPath : lstPaths) {   // 20261025 ZJH 逐个读改前
        FileSnap fs;        // 20261031 ZJH 这个文件的快照
        fs.strPath = strPath;                   // 20261031 ZJH 文件路径
        QFile f(strPath);   // 20261031 ZJH 打开这个文件
        if (f.exists()) {   // 20261025 ZJH 评审 4：在——读得开才算有字节；读不开记下来（不当成「原来没有」，那样撤销时会删它）
            fs.bBefore = f.open(QIODevice::ReadOnly);  // 20261031 ZJH 读得开才算改前在
            fs.bUnreadable = !fs.bBefore;              // 20261031 ZJH 在但读不开就标成读不开
            if (fs.bBefore) fs.baBefore = f.readAll();  // 20261031 ZJH 读得开就读出全部字节
        }
        vec << fs;  // 20261031 ZJH 收进结果
    }
    return vec;     // 20261031 ZJH 返回改前的快照
}

// 20261031 ZJH 动手后补上改后的字节：去掉没变的，前后任一次读不开的丢掉并告诉宿主，大文件落临时目录
void UndoSession::finishFiles(QVector<FileSnap>* pVec, QStringList* pUnreadable) {
    if (!pVec) return;  // 20261031 ZJH 没给列表就不做
    for (qsizetype i = pVec->size() - 1; i >= 0; --i) {   // 20261025 ZJH 倒着删没变的
        FileSnap& fs = (*pVec)[i];                        // 20261031 ZJH 这一个文件的快照
        QFile f(fs.strPath);  // 20261031 ZJH 打开这个文件
        const bool bExists = f.exists();                   // 20261025 ZJH 改后在不在
        fs.bAfter = bExists && f.open(QIODevice::ReadOnly);  // 20261031 ZJH 在且读得开才算改后在
        fs.baAfter = fs.bAfter ? f.readAll() : QByteArray();  // 20261031 ZJH 读得开就读出字节，否则为空
        if (fs.bUnreadable || (bExists && !fs.bAfter)) {   // 20261025 ZJH 评审 4：前后任一次读不开：不记（撤销时它不写回），告诉宿主
            if (pUnreadable) *pUnreadable << fs.strPath;   // 20261031 ZJH 调用方要就记下读不开的路径
            pVec->removeAt(i);  // 20261031 ZJH 从列表里去掉
            continue;
        }
        if (fs.bAfter == fs.bBefore && fs.baAfter == fs.baBefore) {   // 20261025 ZJH 没变：不记
            pVec->removeAt(i);                        // 20261031 ZJH 从列表里去掉
            continue;
        }
        spillBlob(&fs.baBefore, &fs.strBeforeBlob);   // 20261025 ZJH P2-b4a 评审 5：大文件落临时目录（比完再落：比较要字节）
        spillBlob(&fs.baAfter, &fs.strAfterBlob);     // 20261031 ZJH 改后的大文件落临时目录
    }
}

// 20261031 ZJH 取一份快照某一边的字节：落在临时目录的读回来，读不回来标成失败
QByteArray UndoSession::snapBytes(const FileSnap& fs, bool bBeforeSide, bool* pOk) {
    if (pOk) *pOk = true;  // 20261031 ZJH 先当成读得回来
    const QString& strBlob = bBeforeSide ? fs.strBeforeBlob : fs.strAfterBlob;  // 20261031 ZJH 这一边落盘的名字
    if (strBlob.isEmpty()) return bBeforeSide ? fs.baBefore : fs.baAfter;   // 20261025 ZJH 在内存里
    QFile f(blobDir().filePath(strBlob));  // 20261031 ZJH 打开临时目录里的那一份
    if (!f.open(QIODevice::ReadOnly)) {   // 20261025 ZJH 临时目录被清了：读不回来（调用方当成写不回）
        if (pOk) *pOk = false;            // 20261031 ZJH 标成读不回来
        return QByteArray();              // 20261031 ZJH 交回空字节
    }
    return f.readAll();                   // 20261031 ZJH 交回读出的字节
}

// 20261031 ZJH 把一步里的盘上文件写回：撤销写改前、重做写改后，盘上现状对不上就跳过并告警
void UndoSession::applyFiles(const QVector<FileSnap>& vecFiles, bool bUndo) {
    QStringList lstWritten;   // 20261025 ZJH 写回 / 删掉了的（审计、重扫方案库）
    bool bRecipeWritten = false;   // 20261025 ZJH P2-b4a 评审 9：写回的里头有没有配方文件（有才叫宿主重扫方案库）
    for (const FileSnap& fs : vecFiles) {   // 20261025 ZJH 逐个写回
        // 20261025 ZJH 评审 2：先核盘上现状——还是这一步做完（撤销）/ 撤完（重做）的样子才写；之后被别处改过
        //（配方管理改名 / 重新分号 / 删掉）就跳过，不把它复活、不盖掉别人的改动
        const bool bExpect = bUndo ? fs.bAfter : fs.bBefore;                  // 20261025 ZJH 此刻该在不在
        bool bExpectOk = true;   // 20261025 ZJH P2-b4a：落临时目录的读得回来吗
        bool bTargetOk = true;   // 20261031 ZJH 写回之后该有的字节读不读得回来
        const QByteArray baExpect = snapBytes(fs, !bUndo, &bExpectOk);        // 20261025 ZJH 此刻该是什么
        const QByteArray baTarget = snapBytes(fs, bUndo, &bTargetOk);         // 20261025 ZJH 写回之后该是什么
        if (!bExpectOk || !bTargetOk) {  // 20261031 ZJH 任一边读不回来
            // 20261031 ZJH 告警：这个文件的字节读不回来，没写回
            noteStepProblem(QCoreApplication::translate("quartz::ui::UndoSession", "撤销记录里「%1」的字节读不回来（临时目录被清了？），没写回").arg(QFileInfo(fs.strPath).fileName()));
            continue;
        }
        QFile fNow(fs.strPath);  // 20261031 ZJH 盘上此刻的文件
        const bool bNowExists = fNow.exists();  // 20261031 ZJH 此刻在不在
        // 20261031 ZJH 此刻的内容对不对：在就读出来比，不在就看此刻本该不在
        const bool bNowOk = bNowExists ? (fNow.open(QIODevice::ReadOnly) && fNow.readAll() == baExpect) : !bExpect;
        if (bNowExists != bExpect || !bNowOk) {  // 20261031 ZJH 在不在或内容对不上：之后被别处改过
            // 20261025 ZJH P2-b5b 评审 5：按文件种类说是谁可能改过（配方文件：配方管理；运行数据 / 模板：运行中的引擎、PLC 写过）
            noteStepProblem(fs.bRecipeFile
                                ? QCoreApplication::translate("quartz::ui::UndoSession", "「%1」在这之后被改过（配方管理改名、重新分号、删除？），没写回").arg(QFileInfo(fs.strPath).fileName())
                                : QCoreApplication::translate("quartz::ui::UndoSession", "「%1」在这之后被改过（运行中的引擎、PLC 或重装写过它？），没写回").arg(QFileInfo(fs.strPath).fileName()));
            continue;
        }
        fNow.close();     // 20261031 ZJH 比完先关掉，下面要写或删
        const bool bExists = bUndo ? fs.bBefore : fs.bAfter;   // 20261025 ZJH 写回之后该在不在
        QString strErr;   // 20261031 ZJH 写盘的错误说明
        if (!bExists) {   // 20261025 ZJH 那一刻没有这个文件：删掉
            if (QFile::exists(fs.strPath) && !QFile::remove(fs.strPath)) {  // 20261031 ZJH 文件在却删不掉
                // 20261031 ZJH 告警：删不掉
                noteStepProblem(QCoreApplication::translate("quartz::ui::UndoSession", "删不掉 %1").arg(fs.strPath));
                continue;
            }
        } else if (!foundation::writeFileAtomic(fs.strPath, baTarget, false, &strErr)) {  // 20261031 ZJH 那一刻有这个文件：原子写回，写不成就告警
            // 20261031 ZJH 告警：写不回，带上原因
            noteStepProblem(QCoreApplication::translate("quartz::ui::UndoSession", "写不回 %1：%2").arg(fs.strPath, strErr));
            continue;
        }
        lstWritten << QFileInfo(fs.strPath).fileName();          // 20261031 ZJH 记下写回的文件名，审计用
        m_lstLastWritten << fs.strPath;   // 20261025 ZJH P2-b5b：全路径（还原监听据此只重读涉及的）
        bRecipeWritten = bRecipeWritten || fs.bRecipeFile;       // 20261031 ZJH 写回的里头有配方文件就记下
        for (const QString& strStale : fs.lstDropAfterWrite) {   // 20261025 ZJH P2-b4a 评审 3：按旧内容建的模型摘要作废（新实例装载时重建）
            if (QFile::exists(strStale)) QFile::remove(strStale);  // 20261031 ZJH 在就删掉
        }
    }
    if (lstWritten.isEmpty()) return;  // 20261031 ZJH 一个都没写回就不留痕
    // 20261025 ZJH 评审 10：留痕（正向那一下有「清掉删除工位的配方参数」，撤 / 重做也要有）、宿主重扫方案库（P2-b4a 评审 9：只有配方文件才重扫）
    if (bRecipeWritten) {
        foundation::Audit::record(bUndo ? QStringLiteral("撤销写回配方文件") : QStringLiteral("重做写回配方文件"), QString(), lstWritten.join(QStringLiteral("、")));   // i18n: skip（审计照旧中文）
        if (m_fnFilesWritten) m_fnFilesWritten();  // 20261031 ZJH 叫宿主重扫方案库
    } else {  // 20261031 ZJH 只写回了模板或运行数据
        foundation::Audit::record(bUndo ? QStringLiteral("撤销写回模板 / 运行数据文件") : QStringLiteral("重做写回模板 / 运行数据文件"), QString(), lstWritten.join(QStringLiteral("、")));   // i18n: skip（审计照旧中文）
    }
}

// 20261031 ZJH 命令里报：这一步没做成
void UndoSession::noteStepFailed(const QString& strWhy) {
    m_bStepFailed = true;   // 20261025 ZJH 这一步没做成
    if (m_strStepFail.isEmpty()) m_strStepFail = strWhy;  // 20261031 ZJH 只记第一个原因
}

// 20261031 ZJH 命令里报：做成了但有告警，多条用分号接起来
void UndoSession::noteStepProblem(const QString& strWhy) {
    if (strWhy.isEmpty()) return;  // 20261031 ZJH 空告警不记
    m_strStepProblem = m_strStepProblem.isEmpty() ? strWhy : m_strStepProblem + QStringLiteral("；") + strWhy;   // i18n: skip（分隔符）
}

// 20261031 ZJH 把方案对齐到一份快照：页签不算已经一样就不动，否则套差量，结构变了交宿主重装
bool UndoSession::alignTo(const QByteArray& baTarget, QString* pWhy) {
    // 20261025 ZJH 评审 2：两边都去掉页签再比（目标是 stepSnapshot 带页签的：有页签时原来永远不等、每次都置脏）
    const QJsonObject oTarget = QJsonDocument::fromJson(baTarget).object();
    if (currentSnapshot() == QJsonDocument(withoutWsTabs(oTarget)).toJson(QJsonDocument::Compact)) return true;   // 20261025 ZJH 已经一样（页签不算）
    bool bStructural = false;                     // 20261025 ZJH 差在结构上没有
    QString strErr;  // 20261031 ZJH 套差量的错误说明
    if (!m_sol.applySnapshotStep(QJsonDocument::fromJson(stepSnapshot()).object(), oTarget, &bStructural, &strErr)) {  // 20261031 ZJH 从此刻的方案套到目标那份
        if (pWhy) *pWhy = strErr;                 // 20261031 ZJH 调用方要就交出原因
        return false;         // 20261031 ZJH 快照读不了
    }
    if (m_fnAfterRestore) {   // 20261025 ZJH 结构变了重装、只差参数刷新
        QString strWhy;       // 20261031 ZJH 宿主说的告警
        if (!m_fnAfterRestore(bStructural, &strWhy) && pWhy) *pWhy = strWhy;  // 20261031 ZJH 重装没成且调用方要原因，就交出告警
    }
    notifyRestored();   // 20261025 ZJH P2-b4b：页面跟上
    return true;        // 20261031 ZJH 对齐了
}

// 20261031 ZJH 事后登记：方案相对上次认得的变了就压一条快照命令，改前取上次认得的
bool UndoSession::recordApplied(const QString& strText, const QString& strMergeKey, bool bTagStation) {
    const QByteArray baNow = currentSnapshot();   // 20261025 ZJH 此刻
    if (baNow == m_baAck) return false;          // 20261025 ZJH 没变：不压
    m_bNextUntagged = !bTagStation;               // 20261025 ZJH P2-b4b 评审 3：模板页这类不认编辑器的工位
    m_stack.push(new SnapshotCommand(*this, strText, m_baAck, baNow, strMergeKey, nowMs()));   // 20261025 ZJH 改前 = 上一次认得的
    m_bNextUntagged = false;                      // 20261031 ZJH 恢复成认工位
    return true;  // 20261031 ZJH 压了一步
}

// 20261031 ZJH 叫一遍快照还原之后的监听
void UndoSession::notifyRestored() {
    for (const std::function<void()>& fn : m_vecRestoreListeners) {  // 20261031 ZJH 逐个叫
        if (fn) fn();  // 20261031 ZJH 空的跳过
    }
}

// 20261031 ZJH 套一步之前先试读两份快照：读不了就记成没做成，文件一个字节不动
bool UndoSession::preflightStep(const QByteArray& baFrom, const QByteArray& baTo) {
    QString strErr;   // 20261025 ZJH 读不了的原因
    vision::Solution probeFrom;   // 20261025 ZJH 空方案上试读（不碰组合根那一份，也没有它的回调）
    vision::Solution probeTo;     // 20261031 ZJH 试读改后那一份用的空方案
    // 20261031 ZJH 两份都读得了就放行
    if (probeFrom.fromJson(QJsonDocument::fromJson(baFrom).object(), &strErr) && probeTo.fromJson(QJsonDocument::fromJson(baTo).object(), &strErr)) return true;
    noteStepFailed(QCoreApplication::translate("quartz::ui::UndoSession", "还原不了这一步：%1").arg(strErr));   // 20261025 ZJH 同 applyStep 的说法
    return false;   // 20261025 ZJH 读不了：文件一个字节不动
}

// 20261031 ZJH 套一步：从一份快照套到另一份，读不了记成没做成，重装没成记告警，最后通知页面
void UndoSession::applyStep(const QByteArray& baFrom, const QByteArray& baTo) {
    bool bStructural = false;   // 20261025 ZJH 结构变了没有
    QString strErr;             // 20261031 ZJH 套差量的错误说明
    if (!m_sol.applySnapshotStep(QJsonDocument::fromJson(baFrom).object(), QJsonDocument::fromJson(baTo).object(), &bStructural, &strErr)) {   // 20261025 ZJH 读不了（不该发生：快照是自己存的）
        noteStepFailed(QCoreApplication::translate("quartz::ui::UndoSession", "还原不了这一步：%1").arg(strErr));   // 20261025 ZJH P2-b2：没做成（栈拨回原位）
        return;                 // 20261031 ZJH 不往下走
    }
    if (m_fnAfterRestore) {     // 20261031 ZJH 宿主给了还原之后的钩子
        QString strWhy;         // 20261031 ZJH 宿主说的告警
        // 20261025 ZJH 方案已经换回去了，重装没成：告警（评审 3：追加，不冲掉之前的；没给原因也要说）
        if (!m_fnAfterRestore(bStructural, &strWhy)) noteStepProblem(strWhy.isEmpty() ? QCoreApplication::translate("quartz::ui::UndoSession", "方案已经换回去了，但重装没成") : strWhy);
    }
    notifyRestored();   // 20261025 ZJH P2-b4b：页面跟上（重装之后）
}

// 20261031 ZJH 撤一步
bool UndoSession::undo(QString* pWhy) { return step(true, pWhy); }
// 20261031 ZJH 重做一步
bool UndoSession::redo(QString* pWhy) { return step(false, pWhy); }

// 20261031 ZJH 叫一遍收掉进行中一步的回调，不重入
void UndoSession::runClosers() {
    if (m_bFlushing || m_bStepping) return;   // 20261025 ZJH 不重入（同 flushPending）
    m_bFlushing = true;                       // 20261031 ZJH 标记正在叫回调
    struct Reset {   // 20261025 ZJH 评审 11：出去时一定放下（回调里抛了也不留着「还在撤」）
        bool& b;     // 20261031 ZJH 要放下的那个标志
        ~Reset() { b = false; }               // 20261031 ZJH 析构时放下标志
    } reset{m_bFlushing};                     // 20261031 ZJH 绑定到正在叫回调的标志，出作用域就放下
    for (const std::function<void()>& fn : m_vecClosers) {  // 20261031 ZJH 逐个叫
        if (fn) fn();  // 20261031 ZJH 空的跳过
    }
}

// 20261031 ZJH 当场叫一遍落盘回调：先收进行中的一步，再叫各落盘回调，不重入
void UndoSession::flushPending() {
    runClosers();   // 20261025 ZJH P2-b4a：进行中的一步先收（宿主核对「栈顶还是不是那一步」之前也要收）
    if (m_bFlushing || m_bStepping) return;   // 20261025 ZJH 落盘回调里（工位表重装的嵌套事件循环）又走到这里：不重入
    m_bFlushing = true;                       // 20261031 ZJH 标记正在落盘
    for (const std::function<void()>& fn : m_vecFlushFns) {  // 20261031 ZJH 逐个叫
        if (fn) fn();  // 20261031 ZJH 空的跳过
    }
    m_bFlushing = false;  // 20261031 ZJH 落盘结束
}

// 20261031 ZJH 撤或重做的共同部分：收尾、核对、落盘、过闸、切工位，再执行这一步并处理没做成与推迟的清栈
bool UndoSession::step(bool bUndo, QString* pWhy) {
    if (pWhy) pWhy->clear();            // 20261031 ZJH 先清空原因
    if (m_bStepping || m_bFlushing) {   // 20261025 ZJH 评审 8：上一步还在执行（反向命令里开了嵌套事件循环）——不重入；P2-b3 评审 4：落盘期间同样
        // 20261031 ZJH 说明上一步还在执行
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::UndoSession", "上一步还在撤 / 重做，等它做完");
        return false;            // 20261031 ZJH 不重入
    }
    m_bLastStepFailed = false;   // 20261025 ZJH 这一次的结论从头算
    m_strLastStepText.clear();   // 20261031 ZJH 这一次执行的步名从头记
    m_lstLastWritten.clear();    // 20261025 ZJH P2-b5b：这一次写回的文件从头记
    // 20261025 ZJH P2-b4a：进行中的一步（就地框选）先收掉、登记上——它的改动已经在方案里、开始时核过，排在核对之前（不然被当成栈外写入清栈）
    runClosers();
    // 20261025 ZJH P2-b3 评审 3：落盘之前先核对认得的方案——防抖中的改动还没进方案，此刻对不上就是栈外写过（PLC / 远程）；
    // 先落盘再核会让落下的那一笔把栈外写入一起认下来（之后撤一步更早的结构步就把它悄悄撤掉了）。对不上：清栈（checkUntouched 里清）、照样落盘
    //（那一笔成了新栈的第一步）、这一次不撤
    const bool bUntouched = checkUntouched();
    // 20261025 ZJH P2-b3：设备窗口这类还在防抖的改动先写掉、登记上（撤的就是它）——放在「有没有可撤的」之前：
    // 栈空时改了曝光马上按撤销，那一笔落盘后就是可撤的那一步；重做方向落下新的一笔会截掉重做，下面照常答「没有可重做的」
    flushPending();
    if (!bUntouched) {  // 20261031 ZJH 栈外写过：栈已作废
        if (pWhy) *pWhy = untouchedReason();                 // 20261031 ZJH 交出作废的原因
        return false;   // 20261031 ZJH 这一次不撤
    }
    if (bUndo ? !m_stack.canUndo() : !m_stack.canRedo()) {   // 20261025 ZJH 没有可撤 / 可重做的
        // 20261031 ZJH 说明没有可撤销或可重做的
        if (pWhy) *pWhy = bUndo ? QCoreApplication::translate("quartz::ui::UndoSession", "没有可撤销的操作") : QCoreApplication::translate("quartz::ui::UndoSession", "没有可重做的操作");
        return false;  // 20261031 ZJH 不撤
    }
    if (m_fnGate && !m_fnGate(pWhy)) return false;   // 20261025 ZJH 此刻不能撤（生产态、框选中、产线闸）
    for (const std::function<bool(QString*)>& fnGuard : m_vecGuards) {   // 20261025 ZJH P2-b4b：页面挂的闸（模板页训练 / 回测在途）
        if (fnGuard && !fnGuard(pWhy)) return false;                     // 20261031 ZJH 有一道闸不放行就不撤
    }
    if (m_fnSettle) m_fnSettle();                    // 20261025 ZJH 编辑器排着的同步先做掉
    if (!checkUntouched()) {                         // 20261025 ZJH 栈外写过：栈已作废
        if (pWhy) *pWhy = untouchedReason();         // 20261031 ZJH 交出作废的原因
        return false;  // 20261031 ZJH 这一次不撤
    }
    const QUndoCommand* pCmd = m_stack.command(bUndo ? m_stack.index() - 1 : m_stack.index());   // 20261025 ZJH 要撤 / 重做的那一步
    const QString strStation = stationOf(pCmd);  // 20261031 ZJH 这一步是哪个工位推的
    const int nIndexBefore = m_stack.index();   // 20261025 ZJH 切工位前的下标与清栈次数（评审 1：切工位时用户丢了那边的草稿会清栈）
    const int nGenBefore = m_nClearGen;         // 20261031 ZJH 切工位前的清栈次数
    if (!strStation.isEmpty() && m_fnEnsureStation && !m_fnEnsureStation(strStation, pWhy)) return false;   // 20261025 ZJH 回不到那个工位
    if (m_nClearGen != nGenBefore || m_stack.index() != nIndexBefore) {   // 20261025 ZJH 切工位途中栈被清 / 动过：这一步已经不是刚才那一步，不撤
        // 20261031 ZJH 栈被清过且有原因就用那个原因，否则说切工位时记录变了
        if (pWhy) *pWhy = m_nClearGen != nGenBefore && !m_strLastClearReason.isEmpty()
                              ? m_strLastClearReason
                              : QCoreApplication::translate("quartz::ui::UndoSession", "切工位时撤销记录变了，这一次没有撤，请再按一次");
        return false;              // 20261031 ZJH 这一次不撤
    }
    const QString strText = bUndo ? m_stack.undoText() : m_stack.redoText();  // 20261031 ZJH 这一步的名字
    m_strLastStepText = strText;   // 20261025 ZJH 评审 2：宿主报「已撤销：…」用这个
    m_strStepProblem.clear();      // 20261031 ZJH 清掉上一步的告警
    m_bStepFailed = false;   // 20261025 ZJH P2-b2：这一步做没做成（命令里报）
    m_strStepFail.clear();   // 20261031 ZJH 清掉上一步没做成的原因
    m_bStepping = true;   // 20261025 ZJH 评审 1：执行期间要清栈的推迟
    m_bBusy = true;       // 20261025 ZJH 下标变化不当成新命令
    if (bUndo) m_stack.undo(); else m_stack.redo();  // 20261031 ZJH 执行这一步
    ++m_nMergeGen;        // 20261025 ZJH P2-b3：撤 / 重做过——之后推进来的不和之前的合
    if (m_bStepFailed) {  // 20261025 ZJH P2-b2：没做成（反向命令被拒、快照读不了）——栈拨回原位，命令看到「在拨回」什么都不做
        m_bRevertingFailed = true;                   // 20261031 ZJH 标记正在拨回
        if (bUndo) m_stack.redo(); else m_stack.undo();  // 20261031 ZJH 反方向再执行一次，拨回原位
        m_bRevertingFailed = false;                      // 20261031 ZJH 拨回结束
    }
    m_bBusy = false;                // 20261031 ZJH 下标变化恢复按新命令认
    m_bStepping = false;            // 20261031 ZJH 执行结束
    noteTop();   // 20261025 ZJH 自己撤 / 重做的：下次栈动时按这个比
    if (m_fnSettle) m_fnSettle();   // 20261025 ZJH 草稿命令撤完：编辑器按模型重画、同步进方案
    acknowledge();                  // 20261025 ZJH 撤 / 重做的结果就是认得的方案
    if (m_bClearPending) {          // 20261025 ZJH 执行期间有人要清栈：这一步做完了，现在清，原因当告警交出去
        m_bClearPending = false;    // 20261031 ZJH 清掉推迟标记
        const QString strReason = m_strPendingReason;  // 20261031 ZJH 推迟的原因
        m_strPendingReason.clear();                    // 20261031 ZJH 清掉推迟的原因
        clear(strReason);  // 20261031 ZJH 现在清栈
        if (m_strStepProblem.isEmpty()) m_strStepProblem = strReason;  // 20261031 ZJH 没有别的告警时把清栈原因当告警
    }
    if (m_bStepFailed) {   // 20261025 ZJH P2-b2：没做成：不记审计、交回假
        m_bLastStepFailed = true;   // 20261025 ZJH 宿主给「放弃撤销记录」的出口（这一步撤不回去，压在下面的也就都撤不了）
        emit changed();             // 20261031 ZJH 通知顶栏按钮
        if (pWhy) *pWhy = m_strStepFail;  // 20261031 ZJH 交出没做成的原因
        return false;                     // 20261031 ZJH 这一步没做成
    }
    foundation::Audit::record(bUndo ? QStringLiteral("撤销") : QStringLiteral("重做"), QString(), strText);   // i18n: skip（审计照旧中文）
    emit changed();                       // 20261031 ZJH 通知顶栏按钮
    if (!m_strStepProblem.isEmpty() && pWhy) *pWhy = m_strStepProblem;   // 20261025 ZJH 撤成了、有告警
    return true;  // 20261031 ZJH 撤或重做成了
}

}  // namespace quartz::ui
