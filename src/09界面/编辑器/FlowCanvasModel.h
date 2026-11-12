#pragma once
// 20260907 ZJH U1-b Task 2（设计 §9）：流程编辑器画布的纯模型层——只做数据变换（增删改节点/边、去重命名、
// 缺省参数填充、成环检测、自动布局、脏检查），不依赖 QGraphicsScene/QWidget 任何绘制设施，可在 QCoreApplication
// 下离屏单元测试。场景层 FlowCanvas（Task 3）拿本类当唯一数据源，每次用户操作（拖入/连线/拖动/改名/删除）
// 都转调本类对应方法，再按返回结果决定要不要真的改场景图形——接口签名是与 Task 3 的契约，不能改
// 20260907 ZJH 终审 m 线程约定：本类**只在界面主线程使用**，内部不加任何锁。唯一的持有者是 FlowEditController
// （画布、工具栏、属性面板都在主线程里对着它读写），运行侧那条链（StationRunner/DisplayThrottle）拿到的是
// Solution::replaceFlow 之后各自的快照，从不碰这个对象。谁哪天想从工位线程读它，必须先自己加同步
#include "Flow.h"
#include "FlowGroups.h"   // 20261011 ZJH Q2d：群组
#include "ToolRegistry.h"
#include <QSet>   // 20260925 ZJH P3 复查 R7：m_setBaseNames
#include <functional>   // 20260926 ZJH P3 复查 R13：改名钩子
#include <QHash>        // 20260925 ZJH B2：改名映射与参数快照
#include <QJsonObject>
#include <QPair>        // 20260914 ZJH M1-T7：restoreNode 的「边 + 原下标」
#include <QString>
#include <QStringList>
#include <QUndoStack>   // 20260914 ZJH M1-T7：撤销栈是模型的一部分（命令只碰模型，栈随模型 load 清空）
#include <QVector>

class QUndoCommand;     // 20261031 ZJH 前置声明，pushCommand 只收指针

namespace quartz::ui {

// 20260922 ZJH **要不要把画布重装一遍**（窗口收敛：RunWindow 调机态那块画布的装载判据）。
// 抽成自由纯函数是为了能被单元用例直接钉住——宿主是 QWidget，测试进程只有 QCoreApplication，
// 建部件会当场中止，而这条判断是纯字符串逻辑，可以真跑。
//
// 为什么非要这条判据不可（两头都会出事）：
// **漏装**：RunWindow 第①步只在 applyPanels() 里调了一次装载，于是左栏换工位、换配方之后，
//   画布还显示着**上一个工位**的流程。只读时是"看错"，接上编辑之后就是"把 A 的草稿写进 B"。
// **多装**：applyPanels() 又会被 applyRoleLayout() 调，而后者挂在 PermGuard::userChanged 上——
//   **每次登录/注销都会触发**。而 FlowCanvasModel::load() 会 `m_undo.clear()` 并重设脏基线（20261025 ZJH P2-b：接了方案会话后只重设基线、不清栈），
//   也就是说一次登录就把用户没应用的草稿连同撤销栈一起抹掉，且不声不响。
//
//   strShown  —— 画布**此刻显示的**工位（空串 = 还没装过）
//   strTarget —— 现在**应该显示的**工位（空串 = 没有工位可显示，也要装一份空流程把旧的清掉）
//   bForce    —— 调用方确知底层数据已变（换了方案/编辑器刚应用过拓扑），工位名没变也必须重装
bool shouldReloadFlow(const QString& strShown, const QString& strTarget, bool bForce);

// 20260925 ZJH P1 复查 R1：编辑区同步的完整判据（在 shouldReloadFlow 外面再包一层「生产态 + 欠账」）。
// 缺陷原貌：生产态换型时，rebuildForNewSolution 发来的**强制重载**被「生产态早退」静默吞掉；
// 回到调机态只做非强制同步，同名工位判"不用重载"——画布与草稿仍是旧方案的，一点「应用」就写进新方案。
//   bSetupMode —— 此刻是不是调机态（编辑区在不在屏上）
//   bForce     —— 这次调用是否要求强制（方案换过了）
//   bPending   —— 之前是否欠着一次强制重载
enum class FlowSyncAction { None, Open, ForceReload };
// 20261031 ZJH decideFlowSync 的结论：这次做什么，之后还欠不欠强制重载
struct FlowSyncDecision {
    FlowSyncAction action = FlowSyncAction::None;  // 20261031 ZJH 这次要做的动作，缺省什么都不做
    bool           bPendingAfter = false;   // 调用之后是否仍欠着
};
// 20261031 ZJH 按上面三个判据加两个工位名，算出这次的动作与调用后的欠账
FlowSyncDecision decideFlowSync(bool bSetupMode, bool bForce, bool bPending, const QString& strShown, const QString& strTarget);

// 20261031 ZJH 画布的纯模型：草稿流程、撤销栈、与方案之间的名字映射，只在界面主线程用
class FlowCanvasModel {
public:
    // 20260907 ZJH 载入草稿并记基线；若所有节点都没坐标（dPosX==0 且 dPosY==0，典型场景是旧方案文件从未在
    // 画布上摆放过、或纯手写 JSON 导入）且节点数 >= 2，先 autoLayout() 写回坐标再记基线——这样自动布局产生的
    // 坐标变化不会被 dirty() 误判成"用户已经动过这份草稿"
    void load(const vision::Flow& flow, const vision::ToolRegistry& registry);
    const vision::Flow& flow() const;   // 当前草稿（只读）
    // 20260908 ZJH 用户实测 bug（改来源/路径后点应用回退成相机）：草稿是 load() 时的值拷贝，属性面板的参数改动走
    // Solution::setParam 直接写方案那份并热更新，草稿毫不知情；应用时若把草稿整份 replaceFlow 回去，就把方案里更新的
    // 参数覆盖成 load 时的旧值。职责边界定为：草稿只拥有拓扑与坐标，已有节点的参数以方案现行为准——本方法返回
    // "节点/边/坐标来自草稿、同名同类型节点的 params 取 liveFlow 那份"的合并副本，新节点与类型已变的节点保留草稿参数。
    // const：不碰 m_flow，dirty()/structureDirty() 语义不变
    vision::Flow flowForApply(const vision::Flow& liveFlow) const;
    // 20260925 ZJH P3 复查 R7：草稿名 → 方案名；空串 = 方案里没有它（新节点，或占了一个改走的旧名）。
    // 公开给编辑器：属性面板改的是**方案**，选中草稿里的节点时要先换成方案名再去方案里找——按草稿名找，
    // 改名后新拖进来的同名节点会打开并改写方案里那个老节点
    QString liveNameOf(const QString& strCur) const;
    // 20260926 ZJH P3 复查 R11：反向——方案名 → 草稿里现在的名字（没改过就是它自己）。「选…」窗的试跑值列要用：
    // 候选按方案名列，试跑值表按草稿名存，改过名的节点原先查不到值（或查到占了旧名的新节点的值）
    QString curNameOf(const QString& strLive) const;
    // 20260926 ZJH D1-P2：草稿节点 strCur 在方案 liveFlow 里**对应**的那个节点名——打开节点设置窗口、属性面板都用它。
    // 比 liveNameOf 多核一道类型：同名但删掉重拖成了别的算子，方案里那个是旧类型的另一个节点，不算对应。
    // 返回空串 = 方案里没有它的对应节点；此时 *pbNameTaken 说明方案里有没有**另一个**节点正叫这个名字
    // （有 = 不能按草稿名去方案里找，找到的是别人：参数会写到那个节点上并热更新到产线）
    QString liveTargetOf(const QString& strCur, const vision::Flow& liveFlow, bool* pbNameTaken) const;
    // 20260926 ZJH P3 复查 R11：删节点时映射里指着它的条目一并擦掉（removeNode 内部做），撤销删除要把它们放回来——
    // 不擦的话「卡尺→左卡尺」删掉左卡尺后条目留着，再把别的节点改名「左卡尺」就有两条同值映射，liveNameOf 按
    // QHash 顺序随机命中，应用时把方案里老卡尺的参数套到另一个节点上。这一对给 RemoveNodeCommand 用
    QHash<QString, QString> liveMappingsOf(const QString& strCur) const;   // 值等于 strCur 的条目（正常 0 或 1 条）
    // 20260926 ZJH P3 复查 R13：映射是相对**某一次装载 / 应用的基线**说的。删节点后「应用」过，方案里那个名字已经是别的
    // 节点（比如新拖进来占了旧名的），再撤销删除时把拍照时的条目放回去，恢复出来的老节点就被绑到方案里另一个节点上——
    // 面板改的是它、应用时它的参数被整份套过来。放回前核对世代号，不一致就不放（按「无映射 = 同名」处理，节点照常恢复）
    int  appliedGen() const { return m_nAppliedGen; }
    void restoreLiveMappings(const QHash<QString, QString>& map, int nAppliedGen);  // 20261031 ZJH 世代号与 appliedGen 不符就不放
    // 20260926 ZJH P3 复查 R13：改名成功（含撤销改名）后回调宿主。试跑值表、图表按跑那一刻的草稿名存键，改名后前缀要跟着换，
    // 否则「选…」的值列、结果页、预览切换器都按新名字查不到（或查到占了旧名的另一个节点的值）
    using RenameHook = std::function<void(const QString& strOld, const QString& strNew)>;
    void setRenameHook(RenameHook fn) { m_fnRenamed = std::move(fn); }  // 20261031 ZJH 宿主注入改名回调
    // 20261112 ZJH 走查修复二复审 N4：节点从草稿里删掉（含撤销添加 / 重做删除）后回调宿主，宿主把按这个名字存的试跑检查项、来历等清掉——
    // 否则关着「改参自动重跑」时，再拖一个同名节点，旧节点的项会「复活」到它头上
    using RemoveHook = std::function<void(const QString& strName)>;
    void setRemoveHook(RemoveHook fn) { m_fnRemoved = std::move(fn); }  // 20261112 ZJH 宿主注入删节点回调
    bool dirty() const;                 // 草稿是否偏离基线：m_flow.toJson() != m_baseline（含坐标，Flow::toJson 已核实序列化 pos）
    // 20260907 ZJH 终审 I2：dirty() 的"只看结构"版本——比较时把每个节点的 "pos" 子对象抠掉再比。坐标不参与
    // 运行（Flow 的执行只看 nodes/edges/params），只挪了几个卡片位置的草稿不该触发一次停机重装。调用方
    // （FlowEditController::applyTopology）据此决定要不要调 fnApplyTopology；坐标本身仍随 replaceFlow 进方案、关窗存盘
    bool structureDirty() const;
    void markApplied();                 // 应用成功后把当前草稿的 toJson() 设为新基线
    // 20261004 ZJH 用户 10-04「拖到节点图后直接可以编辑，删除应用到运行按钮」：画布每次编辑之后自动同步进方案。
    // 同步之前问这一句：这次要同步的是哪一种——
    //   None      没有要同步的（草稿与基线一致，也没有与方案不同的待生效输入图绑定）；
    //   Layout    只挪了卡片位置：坐标写进方案即可，不记审计、不重建运行（坐标不参与运行）；
    //   Structure 结构变了（加 / 删 / 连 / 断 / 改名 / 停用 / 粘贴参数），或登记的输入图绑定与方案此刻的值不同：
    //             整份替换进方案（记审计），运行要跟上。
    // 方案流程取 setLiveFlowProvider 注入的那份；没注入时只看草稿自己的脏
    enum class SyncKind { None, Layout, Structure };
    SyncKind syncKind() const;  // 20261031 ZJH 判这次同步属于上面哪一档
    // 20260907 ZJH 返回去重后的真实节点名：名字取 strDisplay，已被占用则依次尝试追加 " 2"/" 3"…直到唯一；
    // 参数按 ToolRegistry::paramSpecs(strType) 逐条填入缺省值（varDefault），Button 类型不是参数、跳过
    QString addNode(const QString& strType, const QString& strDisplay, double dX, double dY);
    bool removeNode(const QString& strName);   // 连带删除所有以它为端点（from 或 to）的边；节点不存在返回 false
    // 20260907 ZJH 空名/重名（改成一个别的现存节点已占用的名字）都拒绝并回填 pErr；成功后所有边的 strFrom/strTo
    // 里等于 strOld 的都同步改成 strNew。strNew == strOld 视为无操作，直接成功（不算重名冲突）
    // 20260925 ZJH B2：改名时**同步改所有节点参数里对它的引用**（NodeRefs 那张表：输入图键、nodeA/nodeB、判定 useNodes 与
    // 规则字段、发送模板、PLC 写表）。原先只改连线——判定的 useNodes 还写着旧名，读的是一个不存在的节点，不报错。
    // bRewriteRefs = false 只给撤销用：撤销整份还原参数快照，不做反向改写（反向改写会把原本就悬空、恰好叫新名字的引用也改掉）
    bool renameNode(const QString& strOld, const QString& strNew, QString* pErr, bool bRewriteRefs = true);
    // 20260925 ZJH B2：全部节点参数的快照（名 → 参数）与整份还原。改名命令撤销用
    QHash<QString, abi::ParamSet> paramsSnapshot() const;
    void restoreParamsSnapshot(const QHash<QString, abi::ParamSet>& snap);  // 20261031 ZJH 按名字整份放回，快照里没有的节点不动
    // 20260907 ZJH 自环（strFrom == strTo）、重复连线（已存在同方向同端点的边）、成环三种情况拒绝且不写入。
    // 成环判定：试着把边加进去后用 Flow::topoOrder 检查拓扑序节点数是否等于节点总数，不等就说明有环；
    // 此时会把试加的边撤回，并且——如果调用方要——用模型自己独立做的 Kahn 剪枝（反复摘掉入度为 0 的节点及其
    // 出边，摘不掉的剩余节点就是环上及其下游）算出 pCycleNodes，供画布高亮，不依赖 topoOrder 失败时的错误文案
    bool connect(const QString& strFrom, const QString& strTo, QString* pErr, QStringList* pCycleNodes = nullptr);
    bool disconnect(const QString& strFrom, const QString& strTo);   // 精确匹配 (strFrom,strTo) 这一条边；不存在返回 false
    void moveNode(const QString& strName, double dX, double dY);     // 节点不存在则安静地什么都不做
    // 20260907 ZJH 修复轮 1（I3 / 控制端 Ruling 10）：把参数集逐键写进某个节点的草稿参数。原本画布的
    // 「粘贴参数」是 const_cast 掉 flow() 的 const 直接写 m_flow，违反"每个写动作都经模型"这条分层约定，
    // 补这个写接口把那处 cast 换掉。逐键 set 而不是整份赋值：目标节点可能有源节点没有的键（版本差异、
    // 未知键前向兼容），整份覆盖会连它们一起抹掉。不在这里做类型/取值校验——草稿阶段本就允许中间态，
    // 真正的把关在 Solution::replaceFlow 之前的 Flow::validate 与之后逐键 setParam 那一层。节点不存在返回 false
    bool setNodeParams(const QString& strName, const abi::ParamSet& params);
    // 20260918 ZJH 用户 09-18（参考 XXVision 的节点勾选）：停用/启用一个节点。停用的节点引擎跳过、
    // 记 Skipped、不算 NG。节点不存在返回 false；值没变也返回 true（幂等，调用方不必先查）
    bool setNodeEnabled(const QString& strName, bool bEnabled);
    // 20260918 ZJH P1「连线即数据」（用户 09-18 对照 XXVision）：把 strTo 的「输入图键」绑到 strFrom 那条链
    // 出的图上。connect() 成功后自己会调一次，这里公开出来是给命令层做撤销用（记下旧值再写新值）。
    // 返回真 = 真的改了值；节点不吃图、上游出不了图、值本来就对，都返回假
    bool bindImageInput(const QString& strFrom, const QString& strTo);
    // 20260918 ZJH 读某个节点的「输入图键」当前值（命令层拍快照用）。没有这个键或节点不在，返回空串
    // 20260926 ZJH D1-A1：改成**有效值**（与 flowForApply 同一口径）：方案里有对应节点且画布没登记改它时，取方案那份
    // （按改名映射换成草稿名）——草稿对已有节点是装载时的旧值，面板后来改过的它不知道。没注入方案流程时退回草稿
    QString imageInputOf(const QString& strName) const;

    // ---- 20260926 ZJH D1-A1：画布给**已有节点**绑定输入图的「待应用」登记 ----
    // 画布侧只有「输入图键」这一个键会写已有节点（连线自动绑定、删中间节点后回绑），它跟连线一起暂存到「应用」时生效；
    // 登记过的节点，flowForApply 用草稿里的输入图键盖在方案参数上。面板 / 节点设置窗口**明确改了这个键**时由控制器调
    // dropImagePending 撤掉登记（后写者胜）。粘贴参数不走这里——粘到已应用节点直接写方案（见 LiveParamsCommand）
    using LiveFlowFn = std::function<const vision::Flow*()>;
    void setLiveFlowProvider(LiveFlowFn fn) { m_fnLiveFlow = std::move(fn); }   // 控制器注入：当前工位的方案流程
    const vision::Flow* liveFlow() const { return m_fnLiveFlow ? m_fnLiveFlow() : nullptr; }   // 没注入 / 工位不在 → 空
    vision::Flow  effectiveFlow() const;                          // 有方案流程 → flowForApply(它)；没有 → 草稿
    abi::ParamSet effectiveParams(const QString& strCur) const;   // 某节点的有效参数（节点不在 → 空集）
    QVariant      effectiveParam(const QString& strCur, const QString& strKey) const;   // 没有这个键 → invalid
    bool imagePending(const QString& strCur) const { return m_setImagePending.contains(strCur); }  // 20261031 ZJH 该节点的输入图键是否登记为画布待应用
    // 被方案侧撤销过几次。20260926 ZJH D1-R1：按**方案名**计（同一应用世代里方案名不变），草稿名会随改名、删了又拖入同名而串到别的节点上
    int  imageDropSeq(const QString& strCur) const;
    void markImagePending(const QString& strCur) { m_setImagePending.insert(strCur); }   // 命令用
    void unmarkImagePending(const QString& strCur) { m_setImagePending.remove(strCur); }  // 命令用（不计撤销次数）
    // 方案侧后写了方案节点 strLive 的输入图键（面板 / 设置窗口 / 运行画面的信号带的是方案名）：撤掉对应草稿节点的登记并计一次。
    // 草稿里叫 curNameOf(strLive) 的若不是它（它被删了、名字被别的节点占了），不碰那个节点，只计数
    void dropImagePendingLive(const QString& strLive);
    void dropImagePending(const QString& strCur);   // 按草稿名（测试与画布内部用）：等价于 dropImagePendingLive(liveNameOf(strCur))
    // 有没有登记的输入图键与方案此刻的值不同——草稿本身可能没变（草稿是装载时的旧值，恰好等于要绑的键），
    // 只看 dirty() 会漏掉「应用按钮不亮、应用了也不重建」
    bool pendingDiffersFromLive(const vision::Flow& liveFlow) const;
    QVariant draftParam(const QString& strCur, const QString& strKey) const;   // 草稿原值（没有这个键 → invalid）
    bool setDraftParam(const QString& strCur, const QString& strKey, const QVariant& value);   // invalid = 删掉这个键
    // 20260918 ZJH 直接写「输入图键」（命令层撤销时把旧值放回去）。节点不在返回假
    bool setImageInput(const QString& strName, const QString& strKey);
    // 20260907 ZJH 按拓扑深度分层摆放：depth(n) = 所有前驱 depth 的最大值 + 1（无前驱为 0，按 topoOrder 顺序
    // 递推，保证算 depth(n) 时前驱已经算好）；同一 depth 内按 topoOrder 出现顺序编 row 号（0,1,2…）；
    // dPosX = 40 + depth*200，dPosY = 40 + row*120。若当前图成环（topoOrder 节点数对不上）则安静跳过——
    // 正常操作路径下 connect() 已经挡住了成环，这里只是防御外部直接塞进来的非法 Flow
    void autoLayout();
    bool validate(QString* pErr) const;  // 20261031 ZJH 草稿合法性检查，不合法时 pErr 写原因
    // 20260927 ZJH ②：注册表（粘贴时按有效值改写引用要取规格缺省）。没注入时为空
    const vision::ToolRegistry* registry() const { return m_pRegistry; }   // 结构 + 类型：转调 Flow::validate(m_flow, m_pRegistry, pErr)，有注册表就顺带查类型是否已登记

    // ---- 20260914 ZJH M1-T7：撤销/重做 ----
    // 命令入口（总体计划 M1-T7 定的接口名）：QUndoStack::push 会立刻调 redo()。命令对象归栈所有。
    // 栈随 load() 清空——换工位/重载草稿之后，旧命令引用的节点名已经不属于这份草稿（20261025 ZJH P2-b：只清自己那一份；接了方案会话的栈不清，见 setUndoStack）
    void        pushCommand(QUndoCommand* pCmd) { m_pUndo->push(pCmd); }
    QUndoStack* undoStack() { return m_pUndo; }  // 20261031 ZJH 此刻用的撤销栈（自己那份或会话那份）
    const QUndoStack* undoStack() const { return m_pUndo; }  // 20261031 ZJH 只读版本
    // 20261025 ZJH P2-b（设计 2026-10-25-quartz-p2b-undo-design.md P2b-2）：改用方案会话的栈（nullptr = 回到自己那一份）。
    // 用会话的栈时 load() 不清栈——换工位、重铺都不丢撤销；撤哪一步之前由会话把编辑器切回那一步的工位
    void        setUndoStack(QUndoStack* pStack) { m_pUndo = pStack ? pStack : &m_ownUndo; }
    bool        usesOwnUndoStack() const { return m_pUndo == &m_ownUndo; }   // 20261011 ZJH Q2b 评审：只读（用例看撤销 / 重做栈）
    // 下面四个是给命令层的**原位还原**接口（FlowCommands.cpp 用；画布不直接调）。
    // 为什么不是"再 addNode/connect 一次"：Flow::predecessors 按 edges 出现顺序给前驱，双输入算子靠它分 A/B，
    // 追加到末尾就把 A/B 换了位；节点顺序也进方案文件，撤销后 JSON 该逐字等于撤销前
    int  nodeIndex(const QString& strName) const;                       // 不在返回 -1
    int  edgeIndex(const QString& strFrom, const QString& strTo) const;  // 不在返回 -1
    // 20261011 ZJH Q2d：群组（Flow.extra["groups"]：显示与编辑的单位）。setGroups 整份换、不校验（命令与撤销用；规则由 FlowGroups 的纯函数管）
    QVector<vision::FlowGroup> groups() const;
    void setGroups(const QVector<vision::FlowGroup>& vecGroups);        // 20261031 ZJH 整份替换群组表
    // 20261011 ZJH Q2d：这条边的分支标记（空 = 普通边或没有这条边；vision::kBranchElse = 条件的默认支）
    QString edgeBranch(const QString& strFrom, const QString& strTo) const;
    // 20261011 ZJH Q2d：改这条边的分支标记。默认支只能从条件节点连出（与 Flow::validate 同一规矩）；
    // 边不在 / 标记认不出 / 起点不是条件：返回假、一字不改、*pErr 说明
    bool setEdgeBranch(const QString& strFrom, const QString& strTo, const QString& strBranch, QString* pErr = nullptr);
    // 把节点连同它的边放回原下标（下标越界则追加）；名字已存在返回 false 且一字不改。vecEdges 的 int 是边原来的
    // 下标，须升序——按升序逐条 insert，前面的先落位，后面的下标才是对的
    bool restoreNode(const vision::FlowNode& node, int nIndex, const QVector<QPair<vision::FlowEdge, int>>& vecEdges);
    bool restoreEdge(const vision::FlowEdge& edge, int nIndex);        // 同方向同端点的边已存在返回 false
    bool restoreNodeParams(const QString& strName, const abi::ParamSet& params);   // 整份赋值（与 setNodeParams 的逐键覆盖不同）

private:
    vision::Flow                m_flow;               // 当前草稿（编辑器里正在被改的那一份，尚未提交给 Solution）
    QJsonObject                 m_baseline;            // dirty() 的比较基准：上一次 load()/markApplied() 时刻的 m_flow.toJson()
    // 20260925 ZJH B2：**方案里的名字 → 草稿里现在的名字**，只记改过名的节点。flowForApply 靠它
    // ① 给改过名的节点找回方案里那份参数（原先按新名字找不到，退回装载那一刻的草稿参数，装载之后在属性面板改的全丢）；
    // ② 把从方案取回来的参数里的旧名引用改成新名（否则判定取回来的 useNodes 还是旧名）。
    // 装载与应用成功之后清空（那时方案里的名字就是草稿里的名字）
    QHash<QString, QString> m_mapLiveToCur;
    // 20260925 ZJH P3 复查 R7：装载 / 应用成功那一刻草稿里的节点名 = 方案里有的节点名。改名只给**这些**节点记映射——
    // 后来新加的节点（哪怕占了一个改走的旧名）方案里没有，给它记映射会覆盖老节点那条（「拆成左右两个卡尺」实撞）
    QSet<QString>           m_setBaseNames;
    int                     m_nAppliedGen = 0;   // 20260926 ZJH P3 复查 R13：load() / markApplied() 各 ++（见 appliedGen）
    RenameHook              m_fnRenamed;         // 20260926 ZJH P3 复查 R13：见 setRenameHook
    RemoveHook              m_fnRemoved;         // 20261112 ZJH 走查修复二复审 N4：见 setRemoveHook
    LiveFlowFn              m_fnLiveFlow;        // 20260926 ZJH D1-A1：见 setLiveFlowProvider
    QSet<QString>           m_setImagePending;   // 20260926 ZJH D1-A1：输入图键登记为「画布待应用」的草稿节点名（load / markApplied 清空）
    QHash<QString, int>     m_mapImageDropSeq;   // 20260926 ZJH D1-A1/R1：**方案名** → 被方案侧撤销登记的次数（只增不清）
    const vision::ToolRegistry* m_pRegistry = nullptr;   // 查 paramSpecs()/has() 用；不持有所有权，调用方（组合根）保证其生命周期覆盖本对象
    QUndoStack                  m_ownUndo;               // 20261025 ZJH P2-b：自己那一份（没接方案会话时用：用例、独立编辑）
    QUndoStack*                 m_pUndo = &m_ownUndo;    // 20261025 ZJH P2-b：此刻用的栈（接了会话 = 会话那一份）
    // 20260914 ZJH M1-T7：撤销栈（QObject 成员，本类因此不可拷贝——它本来也不该被拷贝）；20261025 ZJH P2-b 拆成上面两个
};

}
