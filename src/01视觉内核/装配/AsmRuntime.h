#pragma once
// 20261010 ZJH Q1-5 装配运行时（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §2、裁定 Q1-c）。
// 一个装配工位一个运行时：装着这个工位的服务——定义、引擎变量（当前品种）、标定、位置端口、运动输出、工步追踪。
// 主干工步（进程内内置工具）按 RunContext::strStation 从运行时目录取它，不经插件 ABI（ADR 0002）。
// 线程：工位线程跑工步、调追踪钩子；界面线程读快照、切品种；组合根在装配期设端口与运动输出（工位启动之前）
// 20261102 ZJH 第 2 刀 P2（U1：品种并进配方）：不再在运行中切品种——引擎变量是「这个工位在当前配方下」那一份，换配方整份重装、运行时连同它换新
#include "AsmMotion.h"
#include "AsmCalibStore.h"
#include "AsmCapsule.h"       // 20261011 ZJH Q2a-T7：工步胶囊
#include "AsmPipeline.h"      // 20261011 ZJH Q2a-T3：本轮上下文 AsmRound
#include "ParamSet.h"         // 20261011 ZJH Q2a-T3：主干节点参数镜像
#include "AsmTrace.h"
#include "AsmVars.h"
#include "AssemblyDef.h"
#include "RunRecord.h"         // vision::RunRecord（一轮结束钩子）
#include <QHash>
#include <QMap>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>   // 20261010 ZJH 评审 I2：品种出口（20261102 ZJH 第 2 刀去掉了；updateRound 照用）
#include <memory>

namespace quartz::align {
class IPositionPort;  // 20261031 ZJH 前置声明：运行时只存位置端口的借用指针
}

namespace quartz::assembly {

// 20261031 ZJH 装配运行时：一个装配工位的定义、引擎变量、标定、追踪与服务指针
class AsmRuntime {
public:
    // 20261010 ZJH strDataDir = recipes/assembly/<工位>（引擎变量与标定都在这里）
    // 20261102 ZJH 第 2 刀 P2（D1）：标定照旧在 strDataDir/calib.json（方案级：换型不重标）；引擎变量改在 strVarsFile（配方的资产目录下，
    // 见 asmRecipeVarsFile），strVarsOwner = 它是谁的（配方的资产前缀，界面改动时核对）。strVarsFile 空 = strDataDir/vars.json（无配方的用例与工具）
    AsmRuntime(const QString& strStation, const AssemblyDef& def, const QString& strDataDir, const QString& strVarsFile = QString(),
               const QString& strVarsOwner = QString());

    // 20261010 ZJH 读引擎变量（当前品种）与标定；读坏的只告警（工位照常能用），总返回 true
    // 20261102 ZJH 第 2 刀 P2：引擎变量文件还不在、旧的当前品种那份（strDataDir/<品种>.vars.json）在 → 先复制过来（asmMigrateLegacyVars），一句话进告警、日志、审计
    bool open(QStringList* pWarnings);

    const QString& station() const { return m_strStation; }   // 20261031 ZJH 工位名（构造时定）
    AssemblyDef def() const;                                  // 定义（拷贝）
    // 换定义（超限、品种等非结构改动即时生效）。拍照位置表、运控平台（构型 / UVW 参数 / 逻辑轴向）改了要重装，组合根负责——
    // 20261012 ZJH Q4 评审 B-13：运动输出层的平台换算、实轴根数、轮询器第 4 根都在装配时定；这里换了 stage 只记一条告警
    void setDef(const AssemblyDef& def);
    // 20261102 ZJH 第 2 刀 P2（U1）：切品种（selectProduct）与品种出口去掉了——换型就是换配方（整份重装）
    AsmVarsStore& vars() { return m_vars; }         // 20261031 ZJH 引擎变量库（这个工位在当前配方下的补偿量、偏置、示教槽、基准）
    AsmCalibStore& calib() { return m_calib; }      // 20261031 ZJH 标定库
    AsmTraceRing& trace() { return m_trace; }       // 20261031 ZJH 追踪环（最近几轮的记录）

    // 20261010 ZJH 服务：工位启动之前设，之后只读（端口与运动输出的寿命由组合根保证长于运行时的使用）
    void setPositionPort(align::IPositionPort* pPort);
    align::IPositionPort* positionPort() const;  // 20261031 ZJH 取位置端口（借用，可能为空）
    void setMotion(std::shared_ptr<IAsmMotion> pMotion);  // 20261031 ZJH 设运动输出（运行时共同持有）
    IAsmMotion* motion() const;                  // 20261031 ZJH 取运动输出（裸指针，可能为空）

    // 20261010 ZJH 追踪钩子（工位线程上调）
    // 动作节点调：这一轮是哪个动作、谁触发的。20261012 ZJH Q7 评审 A-I1：计算 / 全流程开跑时作废 EWMA 的瞄准令牌（这一轮成了再记新的）
    void noteAction(quint64 nRunSeq, AsmAction eAction, AsmSource eSource);
    // 20261012 ZJH Q7 评审 A-I1：这一轮是哪个动作（noteAction 记的；一轮收尾后 / 没记过 = None）。复检据此认「全流程里的复检」
    AsmAction actionOf(quint64 nRunSeq) const;
    void noteNodeStart(quint64 nRunSeq, const QString& strNode);                   // 运行器「节点开始」钩子
    // 20261010 ZJH 评审 C1：这一次调用是不是装配工位的运行器跑的（运行器的「节点开始」钩子刚在本线程上为这个节点、这一轮登记过）。
    // 编辑区试跑 / 单跑都不挂这个钩子——工步据此拒绝执行（不拍照、不下发、不写引擎变量）（20261111 ZJH S5：原来这句还点了节点设置窗口，窗口已撤）
    bool isProductionCall(quint64 nRunSeq, const QString& strNode) const;
    // 20261011 ZJH Q2a-T8 卡片逐段亮起（Q1 M5）：最新一轮还没收尾时已开跑的节点（开跑顺序）；没有在跑的轮次 = 空。界面线程上轮询
    QStringList liveNodes() const;
    void noteSub(quint64 nRunSeq, const QString& strNode, const AsmTraceSub& sub);  // 复合节点调：一个子步（nStartUs 为绝对 nowUs，成条时换算成偏移）
    // 20261106 ZJH 现场简化 P4：标定走位的进度（调机页 ② 状态行「标定中：走位第 k / n 步」）——走位工步每步之前写（工位线程），界面线程读。
    // nPlanned = 各组主走位步数之和（求精、回起点的步不在里面：k 大于 n 时在求精或回起点）；两个数各自原子，读到一前一后不要紧（只给人看）
    void setCalibProgress(int nStep, int nPlanned) { m_nCalibStep.store(nStep); m_nCalibPlanned.store(nPlanned); }
    int calibStep() const { return m_nCalibStep.load(); }         // 20261106 ZJH 走到第几步（0 = 还没走）
    int calibPlanned() const { return m_nCalibPlanned.load(); }   // 20261106 ZJH 主走位一共几步（0 = 还没算出来）
    void finishRun(const vision::RunRecord& rec);                                  // 运行器「一轮结束」钩子：成条进环；引擎变量这一轮改过就落一次盘（裁定 Q1-h）
    void setPersist(bool bOn);                                                     // 一轮结束落不落盘（缺省落；性能评测关掉，只量框架开销）

    // 20261011 ZJH Q2a-T3 主干节点参数镜像（设计 §3.3、裁定 Q2a-2）：装配器装配时从方案整份灌入、方案改参时逐键跟上；
    // 计算段工步与闭环、复检一律从这里取补偿 / 求解 / 判定的参数（不读工具实例那份），「单独按计算」与「闭环里的计算」用同一组参数
    void setNodeParams(const QString& strNode, const abi::ParamSet& params);              // 整份换
    void setNodeParam(const QString& strNode, const QString& strKey, const QVariant& value);   // 一键
    abi::ParamSet nodeParams(const QString& strNode) const;                               // 取一份（没有 = 空，取值时回缺省）

    // 20261011 ZJH Q2a-T3 本轮上下文（计算段五个工步之间传结构体）：按轮次存，一轮结束（finishRun）清掉；最多留 8 轮
    AsmRound round(quint64 nRunSeq) const;                                  // 拷贝（没有 = 全空）
    void updateRound(quint64 nRunSeq, const std::function<void(AsmRound&)>& fn);   // 改（锁内调 fn，fn 不许回调本对象）

    // 20261011 ZJH Q2a-T7 工步胶囊（设计 §5）：工步在生产轮里跑完交一份，每节点留最近一份（检查器显示、重放重算用）
    void noteCapsule(const AsmCapsule& cap);                          // 工位线程上调
    bool capsule(const QString& strNode, AsmCapsule* pOut) const;     // 任意线程取（没有返回 false）

    // 20261011 ZJH Q2a 评审 I3（设计 §3.2：补偿量在检查器里改、记审计）：改当前品种的一个补偿量并立即落盘。
    // nRow = 组号 0–24 / kAsmOffsetRowBase（基础补偿）/ kAsmOffsetRowTarget（目标补偿，只有 X / Y）；nAxis 0 X / 1 Y / 2 D。
    // 越界、非有限数返回 false 且不改；落盘失败时改动保留、返回 false 并说明（下一轮收尾再落）。界面线程上调
    // 20261029 ZJH 审核 A3-2：strProduct = 界面上看到的品种（同 clearBias：与运行时当前品种在同一把锁里核，PLC 刚换了品种就拒——不能改进别的品种的补偿表）
    // 20261102 ZJH 第 2 刀 P2：改核 strOwner = 界面看的那份引擎变量是谁的（vars().owner()）；换过配方（运行时是新的一个）就拒
    bool setOffset(const QString& strOwner, int nRow, int nAxis, double dValue, QString* pErr);
    // 20261013 ZJH Q9c-T4 记抓取位：写进当前品种的引擎变量（示教「记下的抓取位」用它，用掉就清）；当场落盘、记审计。非有限数拒。
    // 20261013 ZJH Q9c 评审 A-M5：没有拾取段拒（*pCode = SectionAbsent；非有限数 Config）
    bool recordGrip(const align::Axis3& axis, QString* pErr, AsmErr* pCode = nullptr);
    // 20261013 ZJH Q9c 评审 A-M1：料位置与它们那份标定（asmCalibRoleOf）的指纹——示教时记进槽，拾取时对不上要重新示教。没有料位置 = 空
    QString partFingerprint() const;
    // 20261013 ZJH Q9c-T4 清掉一槽示教（检查器里的「清这一槽」）：越界拒；当场落盘、记审计；那一槽本来就空也算成功（不记审计）。
    // 20261013 ZJH Q9c-T6 strProduct = 界面上看到的品种（同 clearBias：与运行时当前品种在同一把锁里核，PLC 刚换了品种就拒——不能清掉别的品种的示教）
    // 20261102 ZJH 第 2 刀 P2：改核 strOwner（同 setOffset）
    bool clearPickSlot(const QString& strOwner, int nSlot, QString* pErr);
    // 20261026 ZJH P2-g3（设计 docs/superpowers/specs/2026-10-26-quartz-p2g-target-ref-design.md 裁定 P2g-3）：设一个目标+对象位置的基准（图像位姿：像素、度）——写进 strProduct 那一份引擎变量
    //（品种刚换了拒：基准随品种）、当场落盘、记审计。不是目标+对象位置 / 非有限数拒。界面线程上调
    // 20261102 ZJH 第 2 刀 P2：基准随配方；改核 strOwner（同 setOffset）
    bool setReference(const QString& strOwner, const QString& strPosition, const align::Pose& pose, QString* pErr);
    // 20261012 ZJH Q7 评审 A-I3 / A-Q4：这个装配工位的标定指纹——每个拍照位置的点号、用途、相机、有没有标定、标定时刻与标定数值，排序后取哈希。
    // EWMA 偏置记下它；读入品种时不同就作废（裁定 Q7-R6：只比是不是同一份；拍照位置增删也算换了——B 的平移按点质心量）。
    // 这个工位的位置一份标定都没有 = 空（先不判）
    QString calibFingerprint() const;
    // 20261012 ZJH Q7-T4 清零当前品种的 EWMA 偏置（检查器「清零」）：整段归零、留「手动清零」的归零说明，记审计、立即落盘。
    // 20261012 ZJH Q7 评审 A-M4 / B-Q1：strProduct = 界面上看到的品种，与运行时当前品种在同一把锁里核，不同就拒（品种刚换了）。
    // 没学过（B 是零）的不记不落、返回 true。落盘失败时已清零、返回 false 并说明（下一轮收尾再落）。界面线程上调
    // 20261102 ZJH 第 2 刀 P2：改核 strOwner（同 setOffset）
    bool clearBias(const QString& strOwner, QString* pErr);

private:
    // 20261010 ZJH 一轮还没结束时攒着的追踪
    struct Pending {
        AsmAction                              eAction = AsmAction::None;      // 动作
        AsmSource                              eSource = AsmSource::Unknown;   // 来源
        QHash<QString, qint64>                 mapStartUs;                     // 节点 → 开始时刻（绝对 nowUs）
        QStringList                            lstStarted;                     // 20261011 ZJH Q2a-T8 开跑顺序（同一微秒开跑也不乱）
        QHash<QString, QVector<AsmTraceSub>>   mapSubs;                        // 节点 → 子步（开始为绝对 nowUs）
        qint64                                 nFirstUs = -1;                  // 本轮第一个开跑节点的时刻
    };
    Pending& pendingOf(quint64 nRunSeq);   // 取 / 建（锁内调）
    // 20261012 ZJH Q7-T4（裁定 Q7-R6）刚读进来的品种：EWMA 偏置学过、又不是在现在这份标定下学的 → 整段归零、记审计、立即落盘，
    // 告警追加进 pWarnings。开机读当前品种、切品种读新品种之后各调一次
    void dropStaleBias(QStringList* pWarnings);
    // 20261027 ZJH A2 评审重要 7：引擎变量里与此刻定位方式对不上的上一拍（目标 / 对象，含目标+对象）作废、基准删掉——Mark 位姿与顶点位姿不是一个口径；
    // 换回原来的定位方式时节点参数已回缺省，旧基准也不该复活。有改动立即落盘，告警追加进 pWarnings。开机读当前品种、切品种读新品种、换定义之后各调一次
    void dropStaleLocator(QStringList* pWarnings);

    QString                            m_strStation;   // 工位名
    QString                            m_strDataDir;   // 20261102 ZJH 第 2 刀 P2：工位数据目录（标定在这里；旧的按品种的引擎变量也在这里，迁移用）
    mutable QMutex                     m_mutex;        // 保护 m_def、m_mapPending、服务指针
    AssemblyDef                        m_def;          // 定义
    AsmVarsStore                       m_vars;         // 引擎变量
    AsmCalibStore                      m_calib;        // 标定
    AsmTraceRing                       m_trace;        // 追踪环
    align::IPositionPort*              m_pPort = nullptr;   // 位置端口（借用）
    std::shared_ptr<IAsmMotion>        m_pMotion;      // 运动输出
    QMap<quint64, Pending>             m_mapPending;   // 轮次 → 攒着的追踪（最多留 8 轮，防没收尾的轮次越攒越多）
    std::atomic<bool>                  m_bPersist{true};        // 一轮结束落盘
    std::atomic<int>                   m_nCalibStep{0};         // 20261106 ZJH 现场简化 P4：标定走位走到第几步
    std::atomic<int>                   m_nCalibPlanned{0};      // 20261106 ZJH 现场简化 P4：主走位一共几步
    QHash<QString, abi::ParamSet>      m_mapNodeParams;         // 20261011 ZJH Q2a-T3 主干节点参数镜像（m_mutex 保护）
    QMap<quint64, AsmRound>            m_mapRound;              // 20261011 ZJH Q2a-T3 本轮上下文（m_mutex 保护）
    QHash<QString, AsmCapsule>         m_mapCapsules;           // 20261011 ZJH Q2a-T7 节点 → 最近一份胶囊（m_mutex 保护）
    const quint64                      m_nInstance;             // 20261010 ZJH 评审 C1：实例编号（进程内唯一；线程标记认它不认地址——地址会被下一个对象复用）
    std::atomic<quint64>               m_nSavedRevision{0};     // 上次落盘（或读入）时引擎变量的改动计数
};

// 20261010 ZJH 运行时目录：工位名 → 运行时。组合根装配时加、拆时删；工步按工位名取
class AsmRuntimeDirectory {
public:
    void add(std::shared_ptr<AsmRuntime> pRuntime);  // 20261031 ZJH 登记一个运行时（同名工位覆盖）
    void remove(const QString& strStation);          // 20261031 ZJH 按工位名删掉
    std::shared_ptr<AsmRuntime> runtime(const QString& strStation) const;  // 20261031 ZJH 按工位名取运行时，没有返回空
    QStringList stations() const;                    // 20261031 ZJH 已登记的全部工位名
    void clear();  // 20261031 ZJH 清空目录，一个运行时都不留

private:
    mutable QMutex                                    m_mutex;   // 保护 m_map
    QHash<QString, std::shared_ptr<AsmRuntime>>       m_map;     // 工位名 → 运行时
};

}   // namespace quartz::assembly
