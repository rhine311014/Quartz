#pragma once
// ============================================================================
// 20261025 ZJH P2-b 方案级撤销栈（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md，摸底 2026-10-25-quartz-p2b-undo-survey.md）：
// 一个方案会话一份栈（P2b-1）。
//   · 栈：QUndoStack（上限 200 步）。编辑器的命令照旧推进来（画布、工具流程、工作区），其余调机动作推快照命令（SnapshotCommand）；
//   · 工位：每条推进来的命令记下推的那一刻编辑器在哪个工位（旁表，按命令认；栈每变一次就清掉已经不在栈里的，栈顶新来的一律覆盖——
//     QUndoStack 删重做尾巴时不一定发信号，新命令可能落在已析构命令的旧地址上，见 onIndexChanged）。
//     撤 / 重做前编辑器不在那个工位就先切过去（草稿按方案重载、不清栈），见 P2b-2；
//   · 认得的方案：每次栈自己动过方案（推、撤、重做，编辑器同步完）就记下方案此刻的样子（acknowledge）；
//     下一次撤 / 重做前对不上 = 期间有栈外的写入（PLC / 远程写参数、换型）→ 清栈、说一句，不把别人写进去的悄悄撤掉（P2b-4）；
//   · 事后登记：已经写进方案的改动（右栏面板、判定总表、上下限框……）拿上一次认得的方案当「改前」、此刻当「改后」压一条快照命令（recordApplied）。
// 比较与快照都去掉各节点的工作区页签（wsTabs，Q17 D-b 不进栈；还原时保留此刻的，见 Solution::applySnapshotStep）。
// 本类不认识编辑器与运行窗口：切工位、撤完刷新与同步、能不能撤（调机态、编辑器没锁、产线闸）、快照还原后重装，都经宿主给的函数
// ============================================================================
#include "Solution.h"

#include <QByteArray>
#include <QHash>
#include <QVector>
#include <QObject>
#include <QString>
#include <QUndoCommand>
#include <QUndoStack>

#include <functional>

namespace quartz::ui {

class UndoSession;  // 20261031 ZJH 快照命令与反向命令都要引用会话，先前置声明

// 20261025 ZJH P2-b2：一个盘上文件改前 / 改后的字节（删工位时清掉的同流程其它配方）。不在 = 那一刻这个文件不存在
struct FileSnap {
    QString strPath;          // 20261025 ZJH 文件
    bool bBefore = false;     // 20261025 ZJH 改前在不在
    QByteArray baBefore;      // 20261025 ZJH 改前的字节
    bool bAfter = false;      // 20261025 ZJH 改后在不在
    QByteArray baAfter;       // 20261025 ZJH 改后的字节
    bool bUnreadable = false;  // 20261025 ZJH 评审 4：在、但读不开（杀毒占用、共享冲突）——不记它（finishFiles 丢掉、交给宿主说），不当成「原来没有」
    // 20261025 ZJH P2-b4a 评审 5：大文件（参考图动辄十几 MB）的字节落在会话的临时目录里（按内容哈希命名，同内容只存一份）；空 = 在上面的 ba 里
    QString strBeforeBlob;
    QString strAfterBlob;     // 20261031 ZJH 改后字节落在临时目录里的名字，空表示在内存里
    bool bRecipeFile = true;  // 20261025 ZJH P2-b4a 评审 9：方案库里的配方文件（写回后宿主重扫方案库、审计记「配方文件」）；模板资产（参考图、掩模）为假
    QStringList lstDropAfterWrite;   // 20261025 ZJH P2-b4a 评审 3：写回这一份之后要删掉的派生缓存（按旧内容建的模型摘要：新实例装载时按写回的内容重建）
};

// 20261025 ZJH 方案快照命令：改前 / 改后两份方案（紧凑 JSON，去掉工作区页签）。推进栈时改动已经做了（第一次 redo 什么都不做）；
// 之后的撤销 / 重做 = 会话把「改后 → 改前」（重做：「改前 → 改后」）这一步套到此刻的方案上（只差参数：只改这一步改过的键、热更新——
// 之后才同步进来的编辑器草稿不受牵连；结构变了整份换、宿主重装重铺），见 Solution::applySnapshotStep
// 20261025 ZJH P2b-6 合并：带合并键的两条（同一个参数）相隔不到 1 s 推进来合成一条（改前取前一条的、改后取后一条的）；合完改前 = 改后（改回去了）就作废、出栈
class SnapshotCommand : public QUndoCommand {
public:
    // 20261031 ZJH 构造：记下改前改后两份方案、合并键、推进来的时刻与一起改的盘上文件
    SnapshotCommand(UndoSession& session, const QString& strText, QByteArray baBefore, QByteArray baAfter,
                    const QString& strMergeKey = QString(), qint64 nAtMs = 0, QVector<FileSnap> vecFiles = {});
    void undo() override;   // 20261025 ZJH 改后 → 改前
    void redo() override;   // 20261025 ZJH 第一次：不动（已经做了）；之后：改前 → 改后
    int id() const override;                                  // 20261025 ZJH 有合并键才参与合并
    bool mergeWith(const QUndoCommand* pOther) override;      // 20261025 ZJH 同键、1 s 内
    const QByteArray& before() const { return m_baBefore; }   // 20261025 ZJH 用例看
    const QByteArray& after() const { return m_baAfter; }     // 20261031 ZJH 改后那份，用例看
    // 20261025 ZJH P2-b4c：改后换成新的一份（推迟写回的后半截并进这一步；会话的 amendTop 才调）、改后带不带工作区页签（换的时候按同一种取法）
    void amendAfter(QByteArray baAfter) { m_baAfter = std::move(baAfter); }
    bool withTabs() const { return m_bTabs; }                 // 20261031 ZJH 两份快照是否带工作区页签
    void setWithTabs(bool bTabs) { m_bTabs = bTabs; }         // 20261031 ZJH 推进栈时标明两份快照带不带工作区页签
private:
    UndoSession& m_session;   // 20261025 ZJH 套一步经它（它认得方案与宿主钩子）
    QByteArray m_baBefore;    // 20261025 ZJH 改前
    QByteArray m_baAfter;     // 20261025 ZJH 改后
    QString m_strMergeKey;    // 20261025 ZJH 合并键（空 = 不合并）
    qint64 m_nAtMs = 0;       // 20261025 ZJH 最近一次推进来的时刻（会话的钟）
    int m_nGen = 0;           // 20261025 ZJH P2-b3：推进来时会话的合并代号（中间撤 / 重做过就不合）
    QVector<FileSnap> m_vecFiles;   // 20261025 ZJH P2-b2：一起改了的盘上文件（撤销写回改前、重做写回改后）
    bool m_bFirst = true;     // 20261025 ZJH 第一次 redo（推进栈那一下）
    bool m_bTabs = false;     // 20261025 ZJH P2-b4c：两份快照带工作区页签（recordStep 那种）
};

// 20261025 ZJH P2-b2 反向命令：快照盖不住的动作（改工位名要把盘上整套搬回、切配方要切回去）。推进栈时动作已经做了（第一次 redo 不动）；
// 撤销 / 重做调宿主给的函数——交回假 = 没做成（会话把栈拨回原位、说原因），交回真但 *pWhy 有字 = 做成了、有告警
class ActionCommand : public QUndoCommand {
public:
    using ActionFn = std::function<bool(QString* pWhy)>;  // 20261031 ZJH 撤销或重做做的动作：交回假表示没做成，原因写进「pWhy」
    // 20261031 ZJH 构造：记下撤销与重做两个动作、合并键与推进来的时刻
    ActionCommand(UndoSession& session, const QString& strText, ActionFn fnUndo, ActionFn fnRedo, const QString& strMergeKey = QString(), qint64 nAtMs = 0);
    void undo() override;  // 20261031 ZJH 撤销：调撤销动作
    void redo() override;  // 20261031 ZJH 第一次不动（已经做了），之后调重做动作
    int id() const override;                               // 20261025 ZJH P2-b3：有合并键才参与合并
    bool mergeWith(const QUndoCommand* pOther) override;   // 20261025 ZJH 同键、1 s 内：撤销留前一条的、重做取后一条的（连拖相机参数）
private:
    QString m_strMergeKey;          // 20261025 ZJH 合并键（空 = 不合并）
    qint64 m_nAtMs = 0;             // 20261025 ZJH 最近一次推进来的时刻
    int m_nGen = 0;                 // 20261025 ZJH 推进来时会话的合并代号（中间撤 / 重做过就不合）
    void run(const ActionFn& fn);   // 20261025 ZJH 做一次，结果告诉会话
    UndoSession& m_session;         // 20261025 ZJH 报结果给它
    ActionFn m_fnUndo;              // 20261025 ZJH 撤销做的
    ActionFn m_fnRedo;              // 20261025 ZJH 重做做的
    bool m_bFirst = true;           // 20261025 ZJH 第一次 redo（推进栈那一下）
};

// 20261031 ZJH 方案级撤销会话：一个方案一份栈，记工位、认方案、事后登记，撤与重做都经它
class UndoSession : public QObject {
    Q_OBJECT
public:
    explicit UndoSession(vision::Solution& sol, QObject* pParent = nullptr);  // 20261031 ZJH 构造：接上栈的信号，并认下此刻的方案
    ~UndoSession() override;   // 20261025 ZJH 先断开栈的信号（栈析构时会清栈发信号，那时本类的成员已经析构了一半）

    QUndoStack* stack() { return &m_stack; }               // 20261025 ZJH 编辑器的草稿模型推命令用
    const QUndoStack* stack() const { return &m_stack; }   // 20261031 ZJH 只读的栈，用例与宿主看

    // ---- 宿主给的（都可以不给：用例只测会话本身）----
    void setCurrentStationFn(std::function<QString()> fn) { m_fnCurrentStation = std::move(fn); }   // 推命令那一刻编辑器的工位
    // 撤 / 重做前切到这一步的工位（不清栈、草稿按方案重载）；切不过去交回假、原因写 *pWhy
    void setEnsureStationFn(std::function<bool(const QString& strStation, QString* pWhy)> fn) { m_fnEnsureStation = std::move(fn); }
    void setSettleFn(std::function<void()> fn) { m_fnSettle = std::move(fn); }   // 撤 / 重做前后把编辑器排着的同步当场做掉（撤完还要按模型重画）
    void setGateFn(std::function<bool(QString* pWhy)> fn) { m_fnGate = std::move(fn); }   // 此刻能不能撤（调机态、编辑器没在框选、产线闸）
    // 快照还原之后：bStructural 真 = 结构变了（重装、重铺），假 = 只差参数（刷新界面）。没做成交回假、原因写 *pWhy（告警：方案已经换回去了）
    void setAfterRestoreFn(std::function<bool(bool bStructural, QString* pWhy)> fn) { m_fnAfterRestore = std::move(fn); }

    // ---- 用户动作 ----
    bool undo(QString* pWhy);   // 20261025 ZJH 撤一步；不能撤交回假（*pWhy 写原因）；撤成了但重装没成：交回真、*pWhy 写告警
    bool redo(QString* pWhy);   // 20261025 ZJH 重做一步，同上
    bool canUndo() const { return m_stack.canUndo(); }  // 20261031 ZJH 栈里有没有可撤销的
    bool canRedo() const { return m_stack.canRedo(); }  // 20261031 ZJH 栈里有没有可重做的
    QString undoText() const { return m_stack.undoText(); }  // 20261031 ZJH 下一步撤销的名字
    QString redoText() const { return m_stack.redoText(); }  // 20261031 ZJH 下一步重做的名字
    // 20261025 ZJH P2-b3 评审 2：上一次 undo / redo 真正执行的那一步的名字（撤之前取 undoText 不准：落盘回调会先压一条防抖中的改动，撤的是它）；
    // 执行之前就被拒了是空的
    QString lastStepText() const { return m_strLastStepText; }

    // ---- 写入方告诉会话的 ----
    void acknowledge();                           // 20261025 ZJH 栈认得的写入做完了（编辑器同步完、命令推完）：记下方案此刻的样子
    // 20261025 ZJH 事后登记：方案相对上一次认得的变了就压一条快照命令（没变不压）；交回压没压。
    // strMergeKey 非空（一般是「工位/节点/键」）：与栈顶同键、1 s 内的那条合成一条（连着拖滑条、点微调钮，P2b-6）
    // 20261025 ZJH P2-b4b 评审 3：bTagStation 假 = 不认工位（模板页这类不在编辑器工位上的改动：撤之前不切编辑器）
    bool recordApplied(const QString& strText, const QString& strMergeKey = QString(), bool bTagStation = true);
    // 20261025 ZJH P2-b2 结构动作（加 / 删工位）：改前由宿主在动手前取（stepSnapshot：带页签，删掉的工位撤回来页签也在），改后 = 此刻；
    // vecFiles = 一起改了的盘上文件（captureFiles / finishFiles）。不认工位（加的工位重做前不存在）。方案没变且没有文件变：不压；交回压没压
    // 20261025 ZJH P2-b4a 评审 4：bTagStation 真 = 认推的那一刻编辑器的工位（就地框选 / 训练 / 掩模是工位上的：撤之前先切回去）
    bool recordStep(const QString& strText, const QByteArray& baBefore, const QVector<FileSnap>& vecFiles = {}, bool bTagStation = false);
    QByteArray stepSnapshot() const;   // 20261025 ZJH 评审 6：方案此刻的紧凑 JSON（带工作区页签：结构步与切配方的对齐用；核对「认得的方案」照旧用 currentSnapshot）
    // 20261025 ZJH P2-b4c：一步的后半截来晚了（BV 模板改动等对位指令结束才写回品种模板）——栈顶还是那一步（下标 nIndex、之后没有重做尾巴、
    // 清栈次数还是 nClearGen、是快照步）就把它的改后换成此刻、认下来，交回真；不是（之后又登记过 / 撤过 / 清过）交回假，宿主另登记一步
    bool amendTop(int nIndex, int nClearGen);
    // 20261025 ZJH P2-b2 反向命令（改工位名、切配方）：动作已经做完了，压一条；不认工位
    // 20261025 ZJH P2-b3：strMergeKey 非空——与栈顶同键、1 s 内的那条合成一条（撤销用前一条的、重做用后一条的：连着拖曝光只算一步）
    bool recordAction(const QString& strText, ActionCommand::ActionFn fnUndo, ActionCommand::ActionFn fnRedo, const QString& strMergeKey = QString());
    // 20261025 ZJH P2-b3b：不碰方案的反向命令（通讯插件实例：整机文件）——推之前先核对认得的方案（评审 3：推一条会把此刻的方案认下来，
    // 栈外写入（PLC / 远程写参数）就被吞了；这一步本身不改方案，没理由认）。对不上：清栈、说原因，再推这一条（成了新栈的第一步）
    // 20261025 ZJH P2-b4b2：strMergeKey 非空——同键 1 s 内合成一步（模板页草稿里连着拖的框）
    bool recordNeutralAction(const QString& strText, ActionCommand::ActionFn fnUndo, ActionCommand::ActionFn fnRedo, const QString& strMergeKey = QString());
    // 20261025 ZJH P2-b3：撤 / 重做之前先叫的（设备窗口把还在防抖的改动写掉、登记上——不然撤完一重读它就丢了）；可以挂多个
    void addFlushFn(std::function<void()> fn) { m_vecFlushFns.push_back(std::move(fn)); }
    // 20261025 ZJH P2-b4a：撤 / 重做之前先叫的「收掉进行中的一步」（编辑器就地框选：把手上的框按「完成」收掉、登记上——撤的就是它）。
    // 排在核对栈外写入**之前**：它的改动已经进了方案（松手就生效），开始那一刻核过一次；落盘回调（还没进方案的防抖改动）照旧排在核对之后
    void addStepCloser(std::function<void()> fn) { m_vecClosers.push_back(std::move(fn)); }
    // 20261025 ZJH P2-b4b 评审 7：再挂一道闸（组合根那道之后核）——页面自己知道此刻能不能撤（模板页的训练 / 回测在途），挂在这里用例测得到
    void addGuardFn(std::function<bool(QString* pWhy)> fn) { m_vecGuards.push_back(std::move(fn)); }
    // 20261025 ZJH P2-b4b 评审 1 / 2：快照还原之后（组合根的还原钩子之后）叫——页面按方案重读（模板页抬评估令牌、重列、重评、喊别处）
    void addRestoreListener(std::function<void()> fn) { m_vecRestoreListeners.push_back(std::move(fn)); }
    // 20261025 ZJH P2-b3：当场叫一遍落盘回调（撤 / 重做自己会叫；宿主在核对「栈顶还是不是那一步」之前叫——底栏「撤销这一步」）。落盘期间再叫不重入
    void flushPending();
    static QVector<FileSnap> captureFiles(const QStringList& lstPaths);   // 20261025 ZJH 动手前：读这些文件此刻的字节
    // 20261025 ZJH P2-b4a：一份快照某一边的字节（落在临时目录里的读回来；*pOk 假 = 读不回来）
    static QByteArray snapBytes(const FileSnap& fs, bool bBeforeSide, bool* pOk = nullptr);
    // 20261025 ZJH 动手后：读改后的字节，去掉没变的；读不开的（前后任一次）丢掉、路径写进 *pUnreadable（宿主告诉人：撤销时这几份不会写回）
    static void finishFiles(QVector<FileSnap>* pVec, QStringList* pUnreadable = nullptr);
    // 20261025 ZJH P2-b2：把方案对齐到一份快照（切配方撤 / 重做之后：盘上读回的那份与这一步记下的不同——照抄新建时没存的改动、读盘规整——套差量补齐，
    // 变了结构交宿主重装）。快照读不了交回假、原因写 *pWhy；对上了但宿主重装没成：交回真、*pWhy 写告警
    bool alignTo(const QByteArray& baTarget, QString* pWhy);
    void setFilesWrittenFn(std::function<void()> fn) { m_fnFilesWritten = std::move(fn); }   // 20261025 ZJH 评审 10：撤 / 重做写回过盘上文件之后（宿主重扫方案库）
    bool lastStepFailed() const { return m_bLastStepFailed; }   // 20261025 ZJH 上一次撤 / 重做是执行时没做成（不是闸拦的）：宿主给「放弃撤销记录」的出口
    void setClockFn(std::function<qint64()> fn) { m_fnClock = std::move(fn); }   // 20261025 ZJH 合并用的钟（毫秒；用例换成假钟；缺省单调钟）
    // 20261025 ZJH P2-b3：合并代号——每撤 / 重做一次加一；命令只和同一代号的合（撤 / 重做之后 1 s 内再改同一个参数是新的一步，
    // 不能合进刚撤 / 重做过的那一步，也不能合进撤掉一步后露出来的前一步）
    int mergeGen() const { return m_nMergeGen; }
    bool checkUntouched();                        // 20261025 ZJH 方案还是上一次认得的样子吗；不是（栈外写过）就清栈、交回假
    int clearGeneration() const { return m_nClearGen; }   // 20261025 ZJH P2-b4a 评审 1：清过几次（宿主一段操作期间栈被清了没有）
    // 20261025 ZJH 清栈（换了方案、栈外写入……），strReason 给底栏说。撤 / 重做正在执行那一条命令时（还原后重装重铺里有人要清）推迟到这一步做完再清——
    // QUndoStack 正在跑的命令不能删（评审 1）
    void clear(const QString& strReason);

    QString stationOf(const QUndoCommand* pCmd) const { return m_mapStation.value(pCmd); }   // 20261025 ZJH 这一步是哪个工位推的（空 = 不认工位）
    int taggedCount() const { return static_cast<int>(m_mapStation.size()); }               // 20261025 ZJH 用例：旁表里记着几条（出栈的要清掉）
    vision::Solution& solution() { return m_sol; }         // 20261031 ZJH 会话管着的方案

    // ---- 快照命令用 ----
    QByteArray currentSnapshot() const;                    // 20261025 ZJH 方案此刻（去掉工作区页签）的紧凑 JSON
    bool isUntouched() const { return currentSnapshot() == m_baAck; }   // 20261025 ZJH P2-b4c 评审 I3：只看不清栈（方案还是认得的那一份吗）
    bool stepping() const { return m_bStepping; }                       // 20261031 ZJH 正在撤或重做（这时宿主别登记新步）
    QStringList lastWrittenFiles() const { return m_lstLastWritten; }   // 20261025 ZJH P2-b5b 评审 1：最近一次撤 / 重做写回 / 删掉了哪些文件（全路径；还原监听据此只重读涉及的）   // 20261025 ZJH P2-b5a 评审 1：正在撤 / 重做（宿主这时别登记：会在 QUndoStack 撤销途中推命令）
    void applyStep(const QByteArray& baFrom, const QByteArray& baTo);   // 20261025 ZJH 套一步（快照命令的撤 / 重做里调；读不了记成没做成，重装没成记告警）
    // 20261025 ZJH P2-b4a：两份快照读不读得了（带文件的步先写文件、再套方案——写之前先核这一下；读不了记成没做成、交回假）
    bool preflightStep(const QByteArray& baFrom, const QByteArray& baTo);
    void applyFiles(const QVector<FileSnap>& vecFiles, bool bUndo);    // 20261025 ZJH P2-b2 写回文件（撤销写改前、重做写改后；写不成记告警）
    void noteStepFailed(const QString& strWhy);            // 20261025 ZJH P2-b2 命令里调：这一步没做成（会话把栈拨回原位）
    void noteStepProblem(const QString& strWhy);           // 20261025 ZJH P2-b2 命令里调：做成了、有告警
    bool revertingFailedStep() const { return m_bRevertingFailed; }   // 20261025 ZJH 正在把没做成的那一步拨回去（命令此时什么都不做）
    bool stepFailedSoFar() const { return m_bStepFailed; }             // 20261025 ZJH 评审 3：这一步到此刻有没有报过没做成（快照命令先套方案、成了才写文件）

signals:
    void changed();                               // 20261025 ZJH 栈或能不能撤变了（顶栏按钮跟着）
    void cleared(const QString& strReason);       // 20261025 ZJH 清过栈（底栏说原因）

private:
    void onIndexChanged();                        // 20261025 ZJH 栈的下标变了：新推进来的命令记下工位
    bool step(bool bUndo, QString* pWhy);         // 20261025 ZJH 撤 / 重做的共同部分
    void noteTop();                               // 20261025 ZJH 记下此刻的下标与栈顶（onIndexChanged 认「新来的」用）

    vision::Solution& m_sol;                                   // 20261025 ZJH 方案（组合根那一份）
    QUndoStack m_stack;                                        // 20261025 ZJH 栈
    QHash<const QUndoCommand*, QString> m_mapStation;         // 20261025 ZJH 命令 → 推的那一刻的工位
    QByteArray m_baAck;                                        // 20261025 ZJH 上一次认得的方案
    bool m_bBusy = false;                                      // 20261025 ZJH 本类自己在撤 / 重做（下标变了不当成新命令）
    int m_nLastIndex = 0;                                      // 20261025 ZJH 上一次看到的下标
    const QUndoCommand* m_pLastTop = nullptr;                  // 20261025 ZJH 上一次看到的栈顶（只比地址、不解引用）
    QString m_strStepProblem;                                  // 20261025 ZJH 这一步还原时的问题（重装没成……）
    bool m_bStepFailed = false;                                // 20261025 ZJH P2-b2 这一步没做成
    QString m_strStepFail;                                     // 20261025 ZJH P2-b2 没做成的原因
    bool m_bRevertingFailed = false;                           // 20261025 ZJH P2-b2 正在拨回没做成的那一步
    bool m_bNextUntagged = false;                              // 20261025 ZJH P2-b2 接下来推进来的这条不认工位
    bool m_bLastStepFailed = false;                            // 20261025 ZJH 上一次撤 / 重做是执行时没做成
    std::function<void()> m_fnFilesWritten;                    // 20261025 ZJH 宿主：写回过盘上文件之后
    QVector<std::function<void()>> m_vecFlushFns;              // 20261025 ZJH P2-b3：撤 / 重做之前先叫的
    QVector<std::function<void()>> m_vecClosers;               // 20261025 ZJH P2-b4a：收掉进行中的一步（核对之前叫）
    QVector<std::function<bool(QString*)>> m_vecGuards;        // 20261025 ZJH P2-b4b：再挂的闸
    QVector<std::function<void()>> m_vecRestoreListeners;      // 20261025 ZJH P2-b4b：快照还原之后叫的
    void notifyRestored();                                     // 20261025 ZJH P2-b4b：叫一遍还原监听
    void runClosers();                                         // 20261025 ZJH P2-b4a：叫一遍（不重入）
    qint64 nowMs() const;                                      // 20261025 ZJH 合并用的时刻（假钟 / 单调钟）
    bool m_bStepping = false;                                  // 20261025 ZJH 正在执行撤 / 重做那一条命令（这时要清栈只记下、做完再清）
    bool m_bClearPending = false;                              // 20261025 ZJH 执行期间有人要清栈
    QString m_strPendingReason;                                // 20261025 ZJH 推迟的那次清栈的原因
    int m_nClearGen = 0;                                       // 20261025 ZJH 清过几次（切工位前后比：期间被清了就不撤）
    QStringList m_lstLastWritten;                              // 20261025 ZJH P2-b5b：最近一次撤 / 重做写回了哪些文件
    QString m_strLastClearReason;                              // 20261025 ZJH 最近一次清栈的原因
    std::function<QString()> m_fnCurrentStation;               // 20261025 ZJH 宿主：编辑器此刻的工位
    std::function<bool(const QString&, QString*)> m_fnEnsureStation;   // 20261025 ZJH 宿主：切到这一步的工位
    std::function<void()> m_fnSettle;                          // 20261025 ZJH 宿主：编辑器重画、排着的同步做掉
    std::function<bool(QString*)> m_fnGate;                    // 20261025 ZJH 宿主：此刻能不能撤
    std::function<bool(bool, QString*)> m_fnAfterRestore;      // 20261025 ZJH 宿主：快照还原之后重装 / 刷新
    std::function<qint64()> m_fnClock;                         // 20261025 ZJH 合并用的钟（空 = 单调钟）
    int m_nMergeGen = 0;   // 20261025 ZJH P2-b3：合并代号（见 mergeGen）
    bool m_bFlushing = false;    // 20261025 ZJH P2-b3 评审 4：正在叫落盘回调（工位表落盘会重装、可能弹框：嵌套事件循环里再按撤销不重入）
    QString m_strLastStepText;   // 20261025 ZJH P2-b3 评审 2：上一次真正执行的那一步
};

}  // namespace quartz::ui
