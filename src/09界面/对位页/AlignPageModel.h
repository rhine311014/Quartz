#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-6a：对位窗口的逻辑层（QObject，不含 QWidget——测试进程只有 QCoreApplication 也能完整驱动）。
//
// AlignWindow 只摆控件、把用户动作转成本类的调用、按本类的信号刷新；判断、写回、审计、重装全在这里（照 DeviceFeatureModel /
// StationBindingModel / CalibWizardLogic 的拆法）。
//
// 两类改动，两种生效方式（用户 10-04「改了就生效，不要应用按钮」）：
//   · 结构项（方案 align 段：工位、平台、位置映射、PLC 形态、平台选项）：先改草稿，**停手 1.5 s** 再一次性
//     「AlignConfig::fromJson 校验 → 写 Solution::align 并置脏 → 逐项审计 → 调重装钩子（原来在跑才重新起）」。
//     校验不过 → 草稿整个退回到方案里的样子、状态标红、发 structureReloaded 让界面把编辑器的值退回去。
//     P1 不支持的组合、引用对不上的工位 / 节点 / 通道、寄存器区重叠只告警（琥珀），照写——装配期由引擎拒绝并点名。
//   · 品种项（recipes/align/<工位>/products.json：补偿、精度、次数、求解、候补、延时、曝光）：**即时**写 AlignDataStore
//     （写时复制 + 原子落盘，引擎下一条指令就读到新值），写审计。值没变什么都不做。补偿值受平台选项「补偿上限」约束（07 §8.4）；
//     写补偿值**不切当前补偿号**（QU-15 建议，X-99 不保留）。切当前品种只在对位引擎停着时放行（S-UI-06）。
//     20261007 ZJH P2-3 评审 M1：每写成功一项再经钩子 fnReloadToolParams 请求一次对位工具重载——引擎锁存的虚拟对象使能与产品尺寸（D-149）
//     同样在下一条指令换成新值（BV 界面改参必伴随一次工具重载）。
// 权限：一切改动要「对位设置」（Capability::EditAlign）；入口已经过调机态与权限两道闸，这里提交时再查一次。
// 线程：只在界面线程用。AlignDataStore::editProducts 的回调在写锁里执行，回调里只改副本、不调 store 的任何写接口。
// ============================================================================
#include "AlignHooks.h"   // AlignHooks、AlignTone、AlignStationStatus、AlignImportOutcome
#include "AlignTeachFlow.h"  // 20261007 ZJH P2-5b AlignTeachContext（虚拟对象示教页的前置校验上下文）

#include <QJsonObject>    // 草稿与已写入的 align 段
#include <QObject>        // 信号
#include <QPointer>       // 20261025 ZJH P2-b5b：认得挂过回调的会话
#include <QString>        // 名字与说明
#include <QStringList>    // 下拉候选、告警
#include <functional>     // 审计注入
#include <memory>         // 快照指针

class QTimer;             // 20261031 ZJH 前置声明：结构改动的停手计时器

namespace quartz::align {
struct AlignProductTable;   // 20261005 ZJH 品种表快照
struct AlignCalibRecord;    // 20261005 ZJH 标定快照
}

namespace quartz::ui {

class UndoSession;   // 20261025 ZJH P2-b5b：方案会话的撤销栈

// 20261031 ZJH 对位页的界面模型：结构草稿停手写方案、品种即时写运行数据、标定只读、导入与启停，界面只摆与转发
class AlignPageModel : public QObject {
    Q_OBJECT
public:
    // 20261005 ZJH 审计写法（what, from, to）。缺省 = foundation::Audit::record；测试注入假的收集
    using AuditFn = std::function<void(const QString& strWhat, const QString& strFrom, const QString& strTo)>;

    explicit AlignPageModel(AlignHooks hooks, QObject* pParent = nullptr);  // 20261031 ZJH 构造：存好钩子，建停手计时器，缺省审计写进审计日志
    ~AlignPageModel() override;            // 20261031 ZJH 析构：计时器是子对象，随本对象销毁

    void setAuditFn(AuditFn fn);           // 20261005 ZJH 换审计写法（测试用）
    // 20261025 ZJH P2-b5b：接方案会话的撤销栈——结构项（停手写进方案那一下）、品种项、切当前品种各一步；品种表按文件快照撤，撤完从盘上重读运行数据。
    // fnRecording 假（生产态）不登记；撤之前先落停手里的结构改动；同一个会话只挂一次落盘与还原回调
    void setUndoSession(UndoSession* pSession, std::function<bool()> fnRecording);
    void setStructureDelayMs(int nMs);     // 20261005 ZJH 结构改动的停手时间（缺省 1500 ms）
    int structureDelayMs() const;          // 20261005 ZJH 当前停手时间

    // ---------------- 刷新与状态 ----------------
    void reload();                          // 20261005 ZJH 先把攒着的结构改动写掉，再从方案重读 align 段（开窗、导入后——同一份方案的刷新）
    // 20261006 ZJH 评审 m3：换了方案（换型 recipeChanged）之后的重读。攒着的结构改动属于**旧**方案——作废（不写进新方案、不重装、不记审计），
    // 状态行说一句丢了什么，再按新方案重读。与 reload 只差第一步：reload 先写掉（同方案刷新），这里扔掉
    void reloadForNewSolution();
    bool hasSolution() const;               // 20261005 ZJH 有没有方案（钩子给了非空指针）
    bool configValid() const;               // 20261005 ZJH 方案的 align 段能不能解析（不能 = 结构页只读）
    QString configError() const;            // 20261005 ZJH 解析失败的原因
    bool canEdit() const;                   // 20261005 ZJH 当前用户有「对位设置」权限
    bool engineRunning() const;             // 20261005 ZJH 对位引擎在不在跑（没接钩子按停着算）

    // ---------------- 结构（草稿 → 停手 → 校验 → 写方案 → 重装）----------------
    int workstationCount() const;                  // 20261005 ZJH 草稿里的 BV 工位数
    QString workstationName(int nWs) const;        // 20261005 ZJH 工位名（越界空串）
    QString workstationTitle(int nWs) const;       // 20261005 ZJH 「WS0 预对位」
    int workstationPosNum(int nWs) const;          // 20261005 ZJH 草稿里的位置数（越界 0）
    int workstationCamNum(int nWs) const;          // 20261005 ZJH 草稿里的相机数（越界 1）
    QJsonObject draftSystem() const;               // 20261005 ZJH 草稿的 system 对象
    QJsonObject draftWorkstation(int nWs) const;   // 20261005 ZJH 草稿的工位对象（越界空对象）
    QJsonObject draftPosition(int nWs, int nPos) const;   // 20261005 ZJH 位置 nPos 的映射对象（没映射返回空对象）
    // 20261007 ZJH P2-5a 评审 m4：已经写进方案的 align 段（不是草稿）——「改模板 ▾」按它列入口：草稿里刚改、还没停手生效的映射，
    // 编辑区里未必有那个节点、产线也还没按它装
    QJsonObject appliedAlign() const;
    // 20261005 ZJH 改草稿（值没变返回真、什么都不做；改了就重新计时）。路径见 AlignFieldSpec；工位名 / BV 序号不让改
    bool setSystemValue(const QString& strPath, const QJsonValue& value, QString* pErr = nullptr);
    // 20261031 ZJH 改某个对位工位的草稿字段，工位标识与 BV 序号不让改
    bool setWorkstationValue(int nWs, const QString& strPath, const QJsonValue& value, QString* pErr = nullptr);
    // 20261031 ZJH 改某个工位某个位置映射的草稿字段，还没映射的位置先按缺省建一条
    bool setPositionValue(int nWs, int nPos, const QString& strPath, const QJsonValue& value, QString* pErr = nullptr);
    bool addWorkstation(QString* pErr = nullptr);              // 20261005 ZJH 加一个缺省工位（名字 WS<g>，g 取没用过的最小序号）
    bool removeWorkstation(int nWs, QString* pErr = nullptr);  // 20261005 ZJH 删一个工位（运行数据目录不删，留在盘上）
    bool hasPendingStructure() const;              // 20261005 ZJH 有没有攒着、还没写进方案的结构改动
    void flushStructure();                         // 20261005 ZJH 有攒着的就当场写（关窗、导入、重读前）
    // 20261006 ZJH 评审 M1：程序退出前的当场写——写进方案（置脏、逐项审计、发 solutionEdited），**不重装**对位（退出途中重装既没用、
    // 又拖慢关窗）。组合根接在主窗口「存盘之前」：写完主窗口接着按脏则存，退出不丢停手还没到 1.5 s 的结构改动
    void flushStructureForExit();
    QStringList structureWarnings() const;         // 20261005 ZJH 方案里现在这份配置的告警（P1 不支持 / 引用对不上 / 区重叠）

    // ---------------- 方案里的候选（下拉用）----------------
    QStringList stationNames() const;                       // 20261005 ZJH 方案里的 Quartz 工位名
    QStringList nodeNames(const QString& strStation) const;  // 20261005 ZJH 某 Quartz 工位流程里的节点名
    QStringList channelNames() const;                       // 20261005 ZJH 方案 comm 段里的通道名

    // ---------------- 品种（即时写 AlignDataStore）----------------
    QString storeProblem(int nWs) const;   // 20261005 ZJH 这个工位的运行数据能不能用：空 = 能用；否则说明
    std::shared_ptr<const quartz::align::AlignProductTable> products(int nWs) const;   // 20261005 ZJH 品种表快照（不能用时空指针）
    QJsonObject productJson(int nWs, int nProduct) const;   // 20261005 ZJH 一个品种的 JSON（字段按路径取值；没有返回空对象）
    // 20261031 ZJH 改某个品种的一个字段：校验后即时写进运行数据并记审计
    bool setProductValue(int nWs, int nProduct, const QString& strPath, const QJsonValue& value, QString* pErr = nullptr);
    bool setCurrentProduct(int nWs, int nProduct, QString* pErr = nullptr);   // 20261005 ZJH 切当前品种（只在引擎停着时）

    // ---------------- 标定（只读）----------------
    std::shared_ptr<const quartz::align::AlignCalibRecord> calib(int nWs, int nProduct) const;   // 20261005 ZJH 某品种的标定快照（没有空指针）

    // ---------------- 导入 ----------------
    // 20261005 ZJH 调导入钩子。成功：重读方案、发 solutionEdited、记审计；失败：方案与数据都不动（钩子的约定），*pOut 带报告
    bool runImport(const QString& strDir, const AlignImportChoice& choice, AlignImportOutcome* pOut);   // 20261007 ZJH P2-5b 选项改成结构（R-127 勾选）

    // ---------------- 运行 ----------------
    QVector<AlignStationStatus> status() const;               // 20261005 ZJH 各工位运行状态（没接钩子空表）
    bool startStop(bool bStart, QString* pErr = nullptr);     // 20261005 ZJH 起 / 停对位引擎
    // 20261006 ZJH P1-6b：引擎改了某工位的运行数据（FOFS 补偿、FSPC 切品种、FSSV 存品种、FCLB / FCCI 标定；组合根经 AlignBridge 投回主线程后调）。
    // 只发 productsChanged(该工位下标)，窗口据此刷新品种页与标定页——不重读方案、不碰攒着的结构改动。草稿里没有这个工位：什么都不做
    void noteRuntimeDataChanged(const QString& strWorkstation);

    // ---------------- 20261007 ZJH P2-5b 虚拟对象示教（08 §4.4.2、UI-34）----------------
    // 示教页此刻知道的事：引擎在不在跑、位置数 / 分离 / 扩展数 / 手动选点上限、当前品种与它开没开虚拟对象（运行数据）、各位置映射了哪些节点。
    // 20261007 ZJH P2-5b 评审 m4：结构项一律取**已写进方案**的那份（引擎按它装；停手中的草稿改动不算）。
    // 本页搜到没有（vecObjectOk / vecVirtualOk）与「算过偏移」由页自己填
    AlignTeachContext teachContext(int nWs) const;
    // 20261007 ZJH 投一步给引擎（不阻塞）：要「对位设置」权限、钩子接着；失败 *pErr 说原因。「保存」记一条审计（偏移写进品种并落盘）
    // 20261007 ZJH P2-5b 评审 m3：*pnRequestId（可空）交回引擎分配的请求号
    bool postTeach(int nWs, const AlignTeachRequest& req, QString* pErr, quint64* pnRequestId = nullptr);
    bool teachState(int nWs, AlignTeachState* pOut) const;   // 20261007 ZJH 引擎里那一份示教状态（没接 / 没装配返回假）
    // 20261007 ZJH P2-5b 评审 m1：「保存」这一步引擎回了成功（偏移已写进品种并落盘）之后记一条审计——投递时不记（投进去不等于存成）。
    // strWorkstation 是投递时的工位名（等待期间下拉可能换过）
    void auditTeachSaved(const QString& strWorkstation, const AlignTeachRequest& req);
    // 20261007 ZJH P2-5b 评审 M2：按工位名取引擎里的示教状态（页等的是投递时那个工位，等待期间下拉可能换过）。没接 / 没装配返回假
    bool teachStateOf(const QString& strWorkstation, AlignTeachState* pOut) const;
    // 20261007 ZJH P2-5b μm 显示（系统级 change2um，草稿里的值：勾了立刻按 μm 显示，存储仍是 mm）
    bool umDisplay() const;

signals:
    // 20261005 ZJH 结构页状态行要换一句话（eTone：Ng 红 = 退回 / 重装失败；Warn 琥珀 = 写了但有告警；Ok 绿 = 写入并重装生效）
    void structureStatus(const QString& strText, quartz::ui::AlignTone eTone);
    // 20261005 ZJH 草稿整个换了（重读、校验不过退回、导入后、加删工位）：界面按草稿重建结构页的编辑器
    void structureReloaded();
    // 20261005 ZJH 品种页状态行要换一句话（写入成功 / 被拒）
    void productStatus(const QString& strText, quartz::ui::AlignTone eTone);
    // 20261005 ZJH 工位 nWs 的品种表写成功（界面刷新品种页；切了当前品种也发）
    void productsChanged(int nWs);
    // 20261005 ZJH 方案的 align 段被改了（已置脏）：组合根据此让别的窗口跟着刷新
    void solutionEdited();
    // 20261005 ZJH 对位引擎起停了（运行页按钮与状态跟着刷）
    void engineStateChanged();

private:
    // 20261005 ZJH 停手到点：校验 → 写方案 → 审计 → 重装。20261006 ZJH 评审 M1：bRebuild 假 = 只写方案不重装（程序退出前）
    void applyStructure(bool bRebuild);
    void revertStructure(const QString& strWhy);             // 20261005 ZJH 草稿退回到方案里的样子并标红
    void markPending();                                      // 20261005 ZJH 草稿改了：重新计时、提示「停手片刻就生效」
    bool checkEditable(QString* pErr) const;                 // 20261005 ZJH 能不能改结构：有方案、段能解析、有权限
    void auditStructure(const QJsonObject& joOld, const QJsonObject& joNew);   // 20261005 ZJH 逐叶写结构审计
    QStringList warningsOf(const QJsonObject& joAlign) const;   // 20261005 ZJH 一份 align 段的告警
    QJsonObject workstationsMap(const QJsonObject& joAlign) const;   // 20261005 ZJH 工位名 → 工位对象（审计对齐用）
    quartz::align::AlignDataStore* storeOf(int nWs) const;   // 20261005 ZJH 工位 nWs 的运行数据（钩子；没有空指针）
    double offsetLimit(int nWs, int nAxis) const;            // 20261005 ZJH 工位 nWs 的补偿上限（方案里已写入的那份）
    void audit(const QString& strWhat, const QString& strFrom, const QString& strTo) const;   // 20261005 ZJH 记一条审计

    AlignHooks m_hooks;                 // 20261005 ZJH 组合根给的钩子
    UndoSession* m_pUndoSession = nullptr;          // 20261025 ZJH P2-b5b：方案会话的撤销栈（没接 = 不登记）
    std::function<bool()> m_fnUndoRecording;        // 20261025 ZJH 此刻要不要登记（调机态）
    QPointer<UndoSession> m_pUndoHooked;            // 20261025 ZJH 回调挂在哪个会话上了（只挂一次）
    bool undoRecording() const;                     // 20261025 ZJH 接了会话、调机态、不在撤 / 重做途中
    // 20261025 ZJH 品种表写一下（fnWrite）包成一步：写之前核栈外写入、读 products.json 改前，写完登记（方案没变、文件变了）；不登记时直接写
    bool undoFileStep(const QString& strText, const QString& strFile, const std::function<bool()>& fnWrite);
    void afterUndoRestored();                       // 20261025 ZJH 撤 / 重做还原之后：结构按方案重读、运行数据从盘上重读（变了的请对位工具重载）
    AuditFn m_fnAudit;                  // 20261005 ZJH 审计写法
    QTimer* m_pStructTimer = nullptr;   // 20261005 ZJH 结构改动停手计时器（单发）
    QJsonObject m_joApplied;            // 20261005 ZJH 方案里现在的 align 段（规范化过：缺键补成结构缺省）
    QJsonObject m_joDraft;              // 20261005 ZJH 草稿（界面改的就是它；没有攒着的改动时等于 m_joApplied）
    bool m_bPending = false;            // 20261005 ZJH 有没有攒着的结构改动
    bool m_bConfigValid = true;         // 20261005 ZJH 方案的 align 段能不能解析
    QString m_strConfigError;           // 20261005 ZJH 解析失败的原因
};

}  // namespace quartz::ui
