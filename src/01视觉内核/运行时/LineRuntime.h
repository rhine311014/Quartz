#pragma once
// 20261015 ZJH Q13a-T1 产线运行时（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §3、§5）。
// 整条产线的生命周期只在这里改：状态、命令（MERLIC 命令码）、开机、重装、换型接入、写入权限（接管 / 交还）、审计、出错报警。
// 原来九条启停路各写一份（开机、顶栏、换型、应用拓扑、标定、设备窗口、BV 导入、改表、从机推送），换型那一份漏起了装配工位——收口在这里。
//
// **本类不认识装配器**：每一步由组合根以 LineSteps 注入（src/10应用/LineSteps 造，main 与组合根用例共用一份），同 RecipeManager 的做法——
// 出错、回滚、优雅停止这些手工撞不到的路径可以用假步骤完整单测。
// 线程：只在界面线程用；控制块线程的命令经 QMetaObject::invokeMethod 排队进来（见 LineControlService）
#include "LineResults.h"   // 20261015 ZJH Q13d：结果汇集器（单次运行等它说齐了）
#include "LineTypes.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVector>
#include <functional>
#include <memory>

class QTimer;

namespace quartz::vision {

class RecipeManager;

// 20261015 ZJH 生命周期的每一步（组合根注入；设计 §3.1）
struct LineSteps {
    std::function<bool(QString* pErr)>                  fnAssemble;       // 按方案当前内容装配、不启动
    std::function<bool(bool bStartAlign, QString* pErr)> fnStart;         // 起（空容器拒、装配工位重接、链路、工位与相机、装配工位、对位可选）；失败自己回滚到停着
    std::function<void()>                               fnStop;           // 停（对位 → 链路 → 装配器；拆工位钩子先让装配工位不接新命令、中止、等收尾）
    // 重装 / 复位前的停（链路 → 装配器；对位交给拆工位钩子：在途指令在共同截止内把失败回给 PLC，不急停）；可空 = 用 fnStop（Q13a 评审 A-I4）
    std::function<void()>                               fnStopForRebuild;
    std::function<void()>                               fnRelease;        // 停机：停 + 把装配容器整个拆掉（相机、IO、运动设备、通道关掉）
    std::function<bool()>                               fnStarted;        // 装配器此刻在不在跑（状态由它推出）
    std::function<bool()>                               fnHasStations;    // 装配容器里有没有工位
    std::function<QString()>                            fnBusyAction;     // 正在做动作的装配工位（优雅停止等它；没有 = 空）
    std::function<void()>                               fnQuiesce;        // 装配工位不接新命令（优雅停止的第一步）
    std::function<bool(QString* pErr)>                  fnBeforeStart;    // 启动命令之前（编辑器欠的重装先做）；可空
    std::function<void()>                               fnAfterAssemble;  // 装配成功之后（编辑器欠的重装作废）；可空
    // ---- 20261015 ZJH Q13d（设计 2026-10-15-quartz-q13d-single-job-results-design R2、R10）----
    // 出结果的工位：单次运行的参与工位、连续运行出结果的工位（本机工位去掉装配 / 拍照位置 / 记录 / 对位位置工位）；空 = 不能单次运行
    std::function<QStringList()>                        fnJobStations;
    // 单次运行起：只起装配器（相机、工位线程、方案通道；装配工位轮询、对位、主从都不起），按触发方式戳一下参与工位；失败自己回滚到停着
    std::function<bool(const QStringList& lstStations, QString* pErr)> fnSingleStart;
    std::function<void()>                               fnSingleStop;     // 单次运行停：停装配器（拆工位钩子照常）
    // 迭代参数 → 工位的会话覆盖（空 = 清）：整组核过才设（对上开放参数、类型对、不超规格），不过返回假、*pWhy 写第一条原因、并清掉旧的
    std::function<bool(const QVector<LineIterParam>& vecIter, QString* pWhy)> fnSetIterParams;
    // ---- 20261018 ZJH Q13f（设计 2026-10-18-quartz-q13f-master-slave-design R6）----
    // 要离开连续运行之前：停止 / 中止 / 停机 / 复位 / 卸载，且此刻在连续运行时调（单次运行、重装、换型不调）。
    // 组合根接「给在线的从机发 Stop、等送出」；可空
    std::function<void()>                               fnLeaveRunning;
};

// 20261015 ZJH 重装之后起不起（设计 §3.2）
enum class ReassemblePolicy {
    KeepState,   // 20261015 ZJH 保持原运行态（原来在跑才起）
    Run,         // 20261015 ZJH 装完就起（从机收推送；设备窗口 / BV 导入照传入）
    Stay,        // 20261015 ZJH 装完停着
};

// 20261015 ZJH 接管从哪来（回生产态时只自动交还「进调机态带出」的那种，设计 §5）
enum class TakeOverOrigin {
    Manual,   // 20261015 ZJH 菜单 / 绑定控件手动接管
    Setup,    // 20261015 ZJH 进调机态时带出的接管
};

// 20261015 ZJH 交还的原因（审计里写明）
enum class ReleaseReason {
    Manual,       // 20261015 ZJH 手动交还
    Logout,       // 20261015 ZJH 降回操作员（登出 / 闲置自动登出）
    LeaveSetup,   // 20261015 ZJH 回生产态（只交还进调机态带出的接管）
    Exit,         // 20261015 ZJH 关程序
};

class LineRuntime : public QObject {
    Q_OBJECT
public:
    using DoneFn = std::function<void(const LineResult& result)>;   // 20261015 ZJH 命令完成回调（同步命令当场调、优雅停止等完再调）
    // 20261015 ZJH 审计出口：用户、做了什么、从、到。缺省 foundation::Audit::recordAs（用例注入记录器）
    using AuditFn = std::function<void(const QString& strUser, const QString& strWhat, const QString& strFrom, const QString& strTo)>;

    explicit LineRuntime(QObject* pParent = nullptr);
    ~LineRuntime() override;

    void setSteps(LineSteps steps);                // 20261015 ZJH 注入生命周期的各步（构造后、boot 前调）
    void setAuditFn(AuditFn fn);                   // 20261015 ZJH 换审计出口（用例）
    void setGracefulStopLimitMs(int nMs);          // 20261015 ZJH 优雅停止最多等多久（缺省 10000 ms；用例压短）
    void setBusyPollMs(int nMs);                   // 20261015 ZJH 优雅停止查动作做完没有的间隔（缺省 50 ms；20261029 ZJH 审核 P3c：只因局部等待而忙时欠装重查也用它）

    // ---- 状态（设计 §2）----
    LineState state() const { return m_eState; }                // 20261015 ZJH 当前状态
    bool      running() const;                                  // 20261015 ZJH 运行中（连续或单次）
    bool      busy() const;                                     // 20261015 ZJH 生命周期动作进行中（含换型、优雅停止在等）
    // 20261015 ZJH Q13d 评审 A-I2 / B-I3：此刻的「忙」挡不挡这条命令。唯一的忙是「停止在等这一单做完」时，中止 / 停机 / 复位不挡（设计 R4 / R5：
    // 中止立即、停机 / 复位先中止这一单）——不然外部触发一直不来时要等到作业超时（最多 600 s）才按得动
    bool      busyBlocks(LineCommand eCmd) const;
    QString   busyWhat() const;                                 // 20261015 ZJH 在做什么（界面语言；不忙 = 空）
    QString   busyLabel() const;                                // 20261015 ZJH Q13a-T5 在做什么的短说法（顶栏 chip：启动中 / 停止中 / 换型中…；不忙 = 空）
    // ---- 20261015 ZJH Q13d：作业与单次运行（设计 R1–R5）----
    quint32   runningJobId() const { return m_nJobId; }         // 20261015 ZJH 此刻的作业号（没有作业 = 0；进运行中 / 单次运行时分配，进程内递增）
    // 20261015 ZJH Q13d 评审 A-M8：最近一单单次运行怎么收的尾（已完成 / 失败 = 这一单自己做完或超时；已中止 = 被中止、停机、复位、换型打断；还没有 = None）。
    // 界面据此决定判定块留不留这一单的结果
    LineResultState lastSingleOutcome() const { return m_eLastSingleOutcome; }
    // 20261015 ZJH Q13d 变异 R14：只给用例——当场走一遍作业超时（真定时器排在投递之后，造不出「刚好并好、完成回调还排着时超时」的时序）
    void fireSingleTimeoutForTest() { onSingleTimeout(); }
    bool      singleRunning() const { return m_bSingle; }       // 20261015 ZJH 单次运行进行中（含停止在等这一单做完）
    // 20261015 ZJH 结果汇集器（借用，组合根保证比运行时活得久）：作业开关经它，单次运行等它说齐了。没接时单次运行回「本版不支持」
    void      setResultHub(LineResultHub* pHub);
    void      setSingleJobTimeoutMs(int nMs);                   // 20261015 ZJH 单次运行最多等多久（钳到 [1000, 600000]，缺省 10000）
    QString   lastError() const { return m_strLastError; }      // 20261015 ZJH 最近一次进出错态的原因
    int       stateCode() const;                                // 20261015 ZJH 对 PLC 的状态码（MERLIC 编码，接管时 264）
    quint16   statusBits() const;                               // 20261015 ZJH 状态位字

    // ---- 写入权限（设计 §5）----
    // 20261018 ZJH Q13e-T1（设计 R4）：受控按来源合并——产线控制块（PLC）、IO 控制线（IO）各报各的；任何一份在就受控、界面要先接管。
    // 一份撤了只撤自己那份；一份都不剩时接管随之结束（没有可交还的一方，本机直接控制）。只认 PLC / IO / 主机（Q13f：从机受主机控制，来源 Link），别的来源不理
    void    setRemoteControlled(LineSource eSource, bool bOn);
    void    setRemoteControlled(bool bOn) { setRemoteControlled(LineSource::Plc, bOn); }   // 20261015 ZJH 产线控制块启用 = 受 PLC 控制（Q13e：= PLC 那一份）
    bool    remoteControlled() const { return m_nRemoteMask != 0; }   // 20261015 ZJH 受不受远程控制（Q13e：任何一份在就算）
    bool    remoteControlledBy(LineSource eSource) const;              // 20261018 ZJH Q13e：这一份在不在
    // 20261018 ZJH Q13e：此刻受谁控制（「PLC」「IO」「PLC + IO」；Q13f 加「主机」，如「PLC + 主机」；不受控 = 空）——界面与审计里原来写死的「PLC」按它写
    // 20261019 ZJH Q13f 评审 A-M5：这一份给界面（「主机」随界面语言翻译）；审计与日志在实现里取原文那一份
    QString remoteSourcesText() const;
    bool    takenOver() const { return m_bTakenOver; }          // 20261015 ZJH 界面接管着
    QString takenOverBy() const { return m_strTakenBy; }        // 20261015 ZJH 谁接管的
    TakeOverOrigin takeOverOrigin() const { return m_eOrigin; }  // 20261015 ZJH 接管从哪来
    // 20261015 ZJH 界面此刻能不能管生命周期（不受控，或已接管）；不能时 *pWhy 写原因
    bool    uiMayControl(QString* pWhy) const;
    // 20261015 ZJH 接管：要受控、不忙；已接管时直接成功（不改接管人）。成功记审计「接管产线」
    bool    takeOver(const QString& strUser, TakeOverOrigin eOrigin, QString* pWhy);
    // 20261015 ZJH 交还：没接管时什么都不做；记审计「交还控制」（写明原因）
    void    release(ReleaseReason eWhy);

    // ---- 命令（设计 §3.2）----
    // 20261015 ZJH 统一入口（界面线程）：写入权限 → 忙 → 状态准拒 → 执行。完成时调 fnDone（可空）
    void submit(LineCommand eCmd, const LineCaller& caller, const LineArgs& args, DoneFn fnDone);
    // 20261015 ZJH 开机（设计 §3.4）：启动中 → 装配 → 自动运行时起；失败进出错态（不退出），返回假并写原因
    bool boot(bool bAutoStart, QString* pErr);
    // 20261015 ZJH 重装（应用拓扑、标定、设备窗口、BV 导入、改表、从机推送）：停 → 装配 → 按策略起；bStartAlign 假 = 起线但对位引擎留着停（BV 导入）。
    // 忙时拒；停机中不装（改动已在方案里，复位时按它装配）、返回真；界面 / 重装来源在受 PLC 控制且没接管时拒（Q13a 评审 A-I5），记成欠装，启动前先补
    bool reassemble(const LineCaller& caller, ReassemblePolicy ePolicy, bool bStartAlign, QString* pErr);
    // 20261015 ZJH Q13a 评审 A-C2：重装；正忙（优雅停止在等、本机控制块的命令在执行）时不拒而是记成欠装，忙一结束补做——
    // 策略在补做那一刻按当时的运行态判（保持原运行态 = 那时在跑才起：中间被 PLC 停了就不起）。只给不能拒的来源用（从机收主机推送：方案里的流程已经换了）。
    // 真 = 已装上或已记下；假 = 当场装失败（*pErr 写原因）
    // 20261029 ZJH 审核 A6-1：界面来源里方案已经改了的那几条（标定保存 / 撤销重做、改表 / 卡槽、新建 / 删除装配工位）也走它（LineSteps 的 reassembleFromUi）；
    // 20261029 ZJH 忙时记欠装把「装完就起」（Run）降成「保持原运行态」——补做时不会把忙期间停下的线又起起来
    // 20261029 ZJH 审核 P3c：只因外部的局部等待（ResponsiveWait）而忙时记下的，等待结束后一个查询间隔内就补（等待结束不发 stateChanged，按间隔重查）
    bool reassembleWhenIdle(const LineCaller& caller, ReassemblePolicy ePolicy, bool bStartAlign, QString* pErr);
    // 20261015 ZJH 欠着一次重装（方案改了、运行还是旧的）：启动命令先补装再起；任何一次装配成功都算还了
    bool reassemblyOwed() const { return m_bOwed; }

    // ---- 配方（Q13b，设计 docs/superpowers/specs/2026-10-15-quartz-q13b-recipes-design.md R2）----
    // 20261015 ZJH 配方被卸载了（PLC 发 3）：未装配，重装 / 欠装补做 / 主从推送都不装，准备配方或复位才回来
    bool unprepared() const { return m_bUnprepared; }
    // 20261015 ZJH 此刻准备好的配方号（PLC 的 B+18；卸载态、没接换型管理器、不在方案库里 = 0）。
    // Q13b 评审 A-Q1：停机态也报 0（相机、IO、通道都放了，同卸载）；撞号的临时号报 0（不写进文件、下次扫描可能变）
    int  preparedRecipeNo() const;
    // 20261015 ZJH 收不收准备 / 卸载配方（从机没有方案库：组合根关掉，2 / 3 回 0x2205）
    void setRecipeCommandsAvailable(bool bOn, const QString& strWhy) { m_bRecipeCmds = bOn; m_strNoRecipeWhy = strWhy; }
    // 20261015 ZJH 换型接入（设计 §3.3）：把停 / 装 / 起三个回调交给 RecipeManager（起 = 按换型前的运行态），接它的 switching 两头
    void attachRecipeManager(RecipeManager* pMgr);
    // 20261027 ZJH A4（设计 docs/superpowers/specs/2026-10-27-quartz-a4-train-deploy-design.md 裁定 A4-4）：启动闸——交回假 = 此刻不许起线、*pWhy 是拒因。
    // 六路启动命令（界面 / PLC / IO / REST / OPC UA / 主机链路）经 stateAllows 同一句拒（0x2402 状态不允许）；不经命令的自动起线
    //（开机自动运行、重装后起、换型后恢复运行）停在就绪、报一条警告。空 = 不拦（缺省）
    using StartGateFn = std::function<bool(QString* pWhy)>;
    void setStartGate(StartGateFn fn) { m_fnStartGate = std::move(fn); }
    bool startGateAllows(QString* pWhy) const;   // 20261027 ZJH 没接闸 = 准
    // 20261015 ZJH 退出：在等的优雅停止当场按中止收尾、接管自动交还；之后的命令一律拒
    void shutdown();
    // 20261015 ZJH Q13b-T4：开机配方装不上（文件坏了 / 不在了 / 流程缺了）——组合根退回空方案之后用它开机（代替 boot）：
    // 装上空方案、直接进出错态、报警（来源开机，PLC 复位后可准备另一份）。Q13b 评审 A-M2：忙标记一直盖到进出错态，
    // 第一次「不忙」的发布就是出错（原来先开机到未装配、再报出错，PLC 能读到一拍「未装配、不忙、没错」）
    void bootIntoError(const QString& strWhy, quint32 nCode);

signals:
    void stateChanged();                        // 20261015 ZJH 状态、忙、控制方任一变了（界面统一刷新、控制块推状态字）
    // 20261015 ZJH 进了出错态（组合根转给报警台账）。nCode = linecode 里的码；eSource = 出错的那个动作从哪来——
    // 产线控制块只把「不是它自己下的命令」引起的出错当自发错误报给 PLC（照 MERLIC：别的来源的命令引起的错误不报）
    void errorRaised(const QString& strWhy, quint32 nCode, quartz::vision::LineSource eSource);
    // 20261015 ZJH Q13b 评审 A-M5 / B-Q3：一条外部命令没做成、但产线没进出错态（PLC 准备配方：读不进、预检不过、存不下、装配失败已回滚）——
    // 组合根进报警台账（警告级），现场看得到 PLC 报的错是怎么回事（原来只有审计与日志）
    void warningRaised(const QString& strWhy);

private:
    // 20261015 ZJH 生命周期动作的忙标记（构造置忙、析构清忙，各自发 stateChanged）
    class BusyScope;
    friend class BusyScope;

    // 20261015 ZJH 命令的状态准拒（设计 §3.2 表）：不准时写错误码与原因
    bool stateAllows(LineCommand eCmd, LineResult* pRes) const;
    // 20261015 ZJH 写入权限准拒（设计 §5）
    bool accessAllows(const LineCaller& caller, LineResult* pRes) const;
    void doStart(const LineCaller& caller, const LineArgs& args, const DoneFn& fnDone);   // 20261015 ZJH 启动（Q13d：args 带迭代参数）
    void doStop(const LineCaller& caller, bool bGraceful, const DoneFn& fnDone);     // 20261015 ZJH 停止（优雅）/ 中止
    void doHalt(const LineCaller& caller, const DoneFn& fnDone);                     // 20261015 ZJH 停机
    void doReset(const LineCaller& caller, const DoneFn& fnDone);                    // 20261015 ZJH 复位
    void doPrepare(const LineCaller& caller, const LineArgs& args, const DoneFn& fnDone);   // 20261015 ZJH Q13b：准备配方
    void doUnprepare(const LineCaller& caller, const DoneFn& fnDone);                // 20261015 ZJH Q13b：卸载配方
    void onGracefulTick();                                                           // 20261015 ZJH 优雅停止：查一次动作做完没有
    // 20261015 ZJH 优雅停止收尾（停、记审计、回调）；bByExit = 退出时当场按中止收（Q13a 评审 B-M7：审计写明）
    void finishGracefulStop(bool bTimedOut, bool bByExit = false);
    void onSwitching(bool bBusy, const QString& strWhat);                            // 20261015 ZJH 换型开始 / 结束
    // ---- 20261015 ZJH Q13d：单次运行与作业 ----
    // 20261015 ZJH 启动类命令的前置钩子（欠的重装、编辑器欠的重装）：假 = 钩子失败或状态变了、已回过 fnDone
    bool runStartHooks(const LineCaller& caller, LineCommand eCmd, const DoneFn& fnDone);
    void doSingleJob(const LineCaller& caller, const LineArgs& args, const DoneFn& fnDone);   // 20261015 ZJH 单次运行
    void onSingleDone(quint32 nJobId, quint32 nResultId, int nState);   // 20261015 ZJH 汇集器说这一单出结果了（投回界面线程之后）
    void onSingleTimeout();                                            // 20261015 ZJH 单次运行超时：补一条「失败」、收尾
    // 20261015 ZJH 单次运行收尾：停装配器、清会话覆盖、回就绪、记审计；停止在等的话回它
    void finishSingle(quint32 nResultId, int nState);
    // 20261015 ZJH 复位 / 停机 / 退出 / 换型之前：中止这一单（补一条「已中止」、清标记；不停装配器——调用方接着自己停）
    void abandonSingle();
    bool applyIterParams(QString* pWhy);   // 20261015 ZJH 这一段运行的迭代参数 → 会话覆盖（空 = 清）；不过：作废并清掉、返回假
    void syncJob();                        // 20261015 ZJH 按状态开 / 结束连续作业（进运行中开一个、离开结束），在状态推送之前
    // 20261015 ZJH 装配成功之后：没有工位 → 未装配，否则 → 就绪（不起）
    void settleAssembled();
    void setState(LineState eState);                                                 // 20261015 ZJH 改状态并发 stateChanged（没变且忙没刚结束不发）
    void enterError(const QString& strWhy, quint32 nCode, LineSource eSource);       // 20261015 ZJH 进出错态：记原因、先发 errorRaised 再发 stateChanged
    void flushBusyEnded();                                                           // 20261015 ZJH 忙刚结束而还没发过：补发一次（各入口收尾的兜底）
    void stopForRebuild();                                                           // 20261015 ZJH 重装 / 复位前的停（没注入用 fnStop）
    void leaveRunning();                                                             // 20261018 ZJH Q13f-T2：此刻在连续运行就调 fnLeaveRunning（停的命令在停线之前调）
    void noteAssembled();                                                            // 20261015 ZJH 装配成功之后：编辑器欠的重装作废、运行时欠的也还了
    // 20261015 ZJH 记下欠一次重装（bAuto = 忙完自动补；假 = 只在启动前补）
    void owe(const LineCaller& caller, ReassemblePolicy ePolicy, bool bStartAlign, bool bAuto);
    void maybeFlushOwed();                                                           // 20261015 ZJH 不忙了且欠着自动补的那种：排到下一拍补做
    void audit(const LineCaller& caller, const QString& strWhat, const QString& strFrom, const QString& strTo);   // 20261015 ZJH 记审计
    bool hasStations() const;                                                        // 20261015 ZJH 装配容器里有没有工位（没注入 = 有）
    bool started() const;                                                            // 20261015 ZJH 装配器在不在跑（没注入 = 按状态）

    LineSteps     m_steps;                                // 20261015 ZJH 生命周期的各步
    AuditFn       m_fnAudit;                              // 20261015 ZJH 审计出口
    LineState     m_eState = LineState::Preoperational;   // 20261015 ZJH 当前状态（开机前 = 启动中）
    QString       m_strBusyWhat;                          // 20261015 ZJH 同步动作在做什么（空 = 不忙）
    // 20261015 ZJH Q13a 评审 A-M1：同步动作刚结束、「不忙」还没发——与随后的最终状态合成一发（不让控制块写出一拍「就绪、不忙」的瞬态）
    bool          m_bBusyEnded = false;
    QString       m_strLastError;                         // 20261015 ZJH 最近一次进出错态的原因
    quint8        m_nRemoteMask = 0;                      // 20261018 ZJH Q13e-T1：受控来源的位（PLC = 1、IO = 2；原来是一个「受 PLC 控制」布尔；20261019 ZJH Q13f 评审 B-M7：主机 = 4）
    bool          m_bTakenOver = false;                   // 20261015 ZJH 界面接管着
    QString       m_strTakenBy;                           // 20261015 ZJH 接管人
    TakeOverOrigin m_eOrigin = TakeOverOrigin::Manual;    // 20261015 ZJH 接管从哪来
    bool          m_bShutdown = false;                    // 20261015 ZJH 已退出（命令一律拒）
    // 20261015 ZJH Q13a 评审 B-I3：启动命令的前置钩子（编辑器欠的重装）期间，经组合根回到 reassemble 的出错与审计算在这条命令的调用者头上——
    // 否则 PLC 的启动里钩子重装失败会先以「重装」来源报一遍自发错误（原因 0），命令结果再报一遍（原因 5）
    bool          m_bInStartHook = false;                 // 20261015 ZJH 正在跑启动前钩子
    LineCaller    m_hookCaller;                           // 20261015 ZJH 钩子所属命令的调用者
    // ---- 优雅停止（设计 §3.2：定时器查，界面线程不阻塞）----
    QTimer*       m_pGraceTimer = nullptr;                // 20261015 ZJH 查动作做完没有的定时器
    bool          m_bGraceful = false;                    // 20261015 ZJH 正在等
    LineCaller    m_graceCaller;                          // 20261015 ZJH 谁下的停止（审计）
    DoneFn        m_fnGraceDone;                          // 20261015 ZJH 等完调的回调
    QElapsedTimer m_graceClock;                           // 20261015 ZJH 等了多久
    int           m_nGraceLimitMs = 10000;                // 20261015 ZJH 最多等多久
    int           m_nBusyPollMs = 50;                     // 20261015 ZJH 查的间隔
    // ---- 欠装（Q13a 评审 A-C2 / A-I5）----
    bool             m_bOwed = false;                     // 20261015 ZJH 欠着一次重装
    bool             m_bOwedAuto = false;                 // 20261015 ZJH 忙完自动补（假 = 只在启动前补：被写入权限拒的那种）
    bool             m_bFlushQueued = false;              // 20261015 ZJH 补做已排到下一拍
    LineCaller       m_owedCaller;                        // 20261015 ZJH 欠的那次的调用者
    ReassemblePolicy m_eOwedPolicy = ReassemblePolicy::KeepState;   // 20261015 ZJH 欠的那次的策略（补做那一刻按当时的运行态判）
    bool             m_bOwedAlign = true;                 // 20261015 ZJH 欠的那次起不起对位
    bool             m_bWaitPollQueued = false;           // 20261029 ZJH 审核 P3c：只因局部等待（ResponsiveWait）而忙时，欠装的重查已排上（不重复排）
    // ---- 配方（Q13b）----
    // 20261015 ZJH 换型管理器（借用，attachRecipeManager 记下）。QPointer：组合根里管理器比运行时后建先死，退出途中控制块推状态时问不到就报 0，不悬空
    QPointer<RecipeManager> m_pRecipeMgr;
    bool             m_bUnprepared = false;               // 20261015 ZJH 配方被卸载了
    bool             m_bRecipeCmds = true;                // 20261015 ZJH 收不收 2 / 3（从机 = 假）
    QString          m_strNoRecipeWhy;                    // 20261015 ZJH 不收时说的原因
    StartGateFn      m_fnStartGate;                       // 20261027 ZJH A4：启动闸（见 setStartGate）
    bool             m_bSwitchByCommand = false;          // 20261015 ZJH 这一次换型是命令（PLC 准备配方）发起的：出错算在命令头上
    LineCaller       m_switchCaller;                      // 20261015 ZJH 那条命令的调用者
    // 20261015 ZJH Q13b 评审 A-I1 / B-I1：卸载态里换型（准备别的号、界面换型）——装配失败时回滚只换回方案内容、不装：
    // 卸载就是 PLC 让视觉放下相机、IO、通道，一条失败的命令不能把旧配方又装回来、变成就绪
    bool             m_bSwitchFromUnprepared = false;     // 20261015 ZJH 这一次换型是从卸载态出发的
    int              m_nSwitchBuilds = 0;                 // 20261015 ZJH 这一次换型里装配回调被调了几次（第二次 = 回滚）
    bool             m_bSwitchSkippedRollback = false;    // 20261015 ZJH 回滚那次没装（换型结束时按卸载态收尾）
    // ---- 换型（设计 §3.3）----
    bool          m_bSwitching = false;                   // 20261015 ZJH 换型进行中
    QString       m_strSwitchWhat;                        // 20261015 ZJH 换成哪一份（忙的说法）
    bool          m_bSwitchWasRunning = false;            // 20261015 ZJH 换型前在不在跑（起回调按它）
    bool          m_bSwitchBuildOk = true;                // 20261015 ZJH 换型里最后一次装配成没成（回滚也没装上 = 出错）
    bool          m_bSwitchTouched = false;               // 20261015 ZJH 换型真的停过产线（存盘失败等提前退出时 = 假，状态原样）
    QString       m_strSwitchErr;                         // 20261015 ZJH 换型里最近一次失败的原因
    LineState     m_eSwitchFrom = LineState::Ready;       // 20261015 ZJH 换型前的状态（出错时审计的「从」）
    // ---- 20261015 ZJH Q13d：作业与单次运行 ----
    struct SingleMailbox;                                 // 20261015 ZJH 汇集器完成回调与运行时之间的交接（运行时先没了，晚到的回调不碰它）
    LineResultHub*  m_pResultHub = nullptr;               // 20261015 ZJH 结果汇集器（借用）
    std::shared_ptr<SingleMailbox> m_pMailbox;            // 20261015 ZJH 交接箱（共享所有权，析构时清掉运行时指针）
    QTimer*         m_pSingleTimer = nullptr;             // 20261015 ZJH 单次运行超时（单发）
    int             m_nSingleTimeoutMs = 10000;           // 20261015 ZJH 单次运行最多等多久
    bool            m_bSingle = false;                    // 20261015 ZJH 单次运行进行中
    LineCaller      m_singleCaller;                       // 20261015 ZJH 谁下的单次运行（审计）
    bool            m_bSingleStopping = false;            // 20261015 ZJH 停止（8）在等这一单做完（算忙）
    bool            m_bSingleFinishing = false;           // 20261021 ZJH HC13-P2（评审 A-I2）：这一单正在收尾（局部循环里排进来的完成回调 / 超时不重入）
    LineResultState m_eLastSingleOutcome = LineResultState::None;   // 20261015 ZJH Q13d 评审 A-M8：最近一单的收尾结果
    LineCaller      m_singleStopCaller;                   // 20261015 ZJH 谁下的停止
    DoneFn          m_fnSingleStopDone;                   // 20261015 ZJH 等完调的回调
    quint32         m_nNextJobId = 1;                     // 20261015 ZJH 下一个作业号（进程内递增，重启归零）
    quint32         m_nJobId = 0;                         // 20261015 ZJH 此刻的作业号（没有 = 0）
    bool            m_bContJob = false;                   // 20261015 ZJH 连续作业开着
    QVector<LineIterParam> m_vecIter;                     // 20261015 ZJH 这一段运行的迭代参数（PLC 启动带来的；自动恢复运行时沿用）
    LineJobTag      m_pendingTag;                         // 20261020 ZJH Q15a：启动命令带的测量号 / 零件号（进运行中开连续作业时交汇集器、用过就清）
};

}   // namespace quartz::vision
