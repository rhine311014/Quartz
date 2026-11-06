#pragma once
// 20261010 ZJH Q1-11 装配工位的组合根接线（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §2、§7）。
// 每个装配工位：校验定义与主干 → 建运行时（引擎变量、标定）→ 接位置端口、运动输出（仿真平台 + 虚拟场景 / PLC 寄存器）、触发中枢、PLC 命令字轮询
// → 运行器挂两个追踪钩子 → 运行时进目录（内置工步按工位名取）。
// 顺序（20261102 ZJH 原写「与 AlignAssembler 同法」，对位接线已随删 BV 删除）：prepare（SolutionAssembler::build 之前：虚拟场景画参考图与首帧、补真标定）→ SolutionAssembler::build →
// build（取运行器与通信通道）→ SolutionAssembler::startAll → start（起 PLC 轮询）。拆工位之前（装配器的钩子）先停轮询、中止在跑的动作、等它收尾
#include "ChannelWordIo.h"          // 20261102 ZJH 决定 U2 删 BV：ChannelWordIo（通信通道 → 字读写；原 AlignAssembler.h 里的 BvChannelWordIo）
#include "AsmIoListener.h"         // 20261018 ZJH Q13e-T4 数字 I/O 触发
#include "AsmPlcPoller.h"
#include "AsmRobotListener.h"      // 20261012 ZJH Q9a-T4 机器人请求
#include "AsmRuntime.h"
#include "AsmSceneRenderer.h"
#include "AsmSimStage.h"
#include "AsmTriggerHub.h"
#include "AssemblerPositionPort.h"
#include "TextLineIo.h"            // 20261012 ZJH Q9a-T3 文本通道 → 一行一问一答（机械手运动输出）
#include "Solution.h"
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>      // 20261010 ZJH 评审 I3：改表交的位置行
#include <functional>   // 20261010 ZJH 评审 I2 / I3：品种出口、改表回调
#include <memory>
#include <vector>

namespace quartz::app {

class SolutionAssembler;  // 20261031 ZJH 前置声明，装配器只借用

// 20261031 ZJH 装配工位的组合根接线：按方案的装配工位建运行时、触发中枢、PLC 轮询与机器人监听
class AssemblyAssembler {
public:
    explicit AssemblyAssembler(std::shared_ptr<assembly::AsmRuntimeDirectory> pDir);  // 20261031 ZJH pDir 是运行时目录，与工具注册共用一份
    ~AssemblyAssembler();  // 20261031 ZJH 停轮询、拆接线后再释放
    AssemblyAssembler(const AssemblyAssembler&) = delete;  // 20261031 ZJH 不可拷贝：持运行时与通道接线
    AssemblyAssembler& operator=(const AssemblyAssembler&) = delete;                  // 20261031 ZJH 不可赋值

    // 20261010 ZJH 配方根（引擎变量、标定、虚拟场景的相对路径都相对它）；缺省 Paths::recipes()
    void setDataRoot(const QString& strRecipesDir);
    // 20261106 ZJH 现场简化 P4：PLC 发标定前核标定来源 Mark 训没训的判法——build 时接给每个工位的触发中枢（见 AsmTriggerHub::setMarkTrainedFn：
    // 在 PLC 轮询线程上调，只能读线程安全的缓存）。空 = 不核（无头运行器不接）
    void setMarkTrainedFn(assembly::AsmTriggerHub::MarkTrainedFn fn);
    // 20261011 ZJH Q2a-T5 prepare 之前：旧版本存的装配工位主干（少了新段）按生成器重生成，现场参数照留、方案置脏、记审计与日志。返回升级了几个
    int upgradeTrunks(vision::Solution* pSol);
    // 20261010 ZJH SolutionAssembler::build 之前：虚拟场景画参考图与首帧（模拟相机打开时要扫到 frame.png、粗定位实例化时要读参考图），按场景补真标定
    bool prepare(const vision::Solution& sol, QString* pErr);
    // 20261010 ZJH SolutionAssembler::build 之后：每个装配工位建运行时与接线；任一工位不合格整体失败并点名
    bool build(const vision::Solution& sol, SolutionAssembler& sa, QString* pErr);
    // 20261010 ZJH SolutionAssembler::startAll 之后：起 PLC 命令字轮询
    bool start(QString* pErr);
    // 20261012 ZJH Q9a 评审 A-I8：顶栏「启动」（不重装）之前调——「停止」走拆工位钩子把接线整批退役了，运行器与通道还是这一代的：
    // 接线不在、方案里又有装配工位时按方案重接（prepare + build，不重建运行器与通道）；接线还在（刚装配过、没起）什么都不做。
    // 原来顶栏「停止 → 启动」与「开机不自动运行」之后机器人请求监听、PLC 命令字轮询再也起不来
    bool rewireForStart(const vision::Solution& sol, SolutionAssembler& sa, QString* pErr);
    // 20261010 ZJH 停 PLC 轮询（运行时保留）
    void stop();
    // 20261015 ZJH Q13a-T2 产线优雅停止的第一步：PLC 命令字轮询与机器人请求监听不再接新命令（新来的当场回「被中止」），
    // 在跑的动作照常做完（产线运行时等它做完再停）。随后的停机拆工位照旧（拆工位第一步本来就是这个）
    void quiesce();
    // 20261010 ZJH 拆工位之前：停轮询、中止在跑的动作并等收尾、运行时出目录、关端口
    void beforeTeardown();

    bool isActive() const { return !m_vecSlots.empty(); }                     // 20261031 ZJH 有在用的接线（装配过且没被拆）就为真，不代表轮询已起
    QStringList stations() const;                                             // 装配工位名
    QStringList positionStations() const;                                     // 全部装配工位用到的位置工位
    assembly::AsmTriggerHub* hub(const QString& strStation) const;            // 触发中枢（没有 = 空）
    QString busyStation() const;                                              // 20261011 ZJH Q2e-T4 动作进行中的第一个装配工位（没有 = 空）
    std::shared_ptr<assembly::AsmRuntime> runtime(const QString& strStation) const;     // 20261031 ZJH 某个装配工位的运行时（没有 = 空）
    std::shared_ptr<assembly::AsmSimStage> simStage(const QString& strStation) const;   // 仿真平台（不是仿真 = 空）
    std::shared_ptr<assembly::AsmSceneRenderer> scene(const QString& strStation) const;  // 虚拟场景（没有 = 空）
    QStringList warnings() const { return m_lstWarn; }  // 20261031 ZJH 全部告警的拷贝
    // 20261011 ZJH Q2a-T8 某个装配工位的告警（阶段板动作条下面显示，Q1 M2）
    QStringList warningsOf(const QString& strStation) const { return m_mapWarn.value(strStation); }
    // 20261014 ZJH Q10c-T3 已交给位置端口的采集序列名（拍照阶段引用的、装配期核过可用的；用例与诊断）
    QStringList acqSequenceNames() const { return m_port.acqSequenceNames(); }
    // 20261012 ZJH Q9a-T4 阶段板「机器人」按钮：这个装配工位的机械手链路一句话（运动输出 / 机器人请求的文本通道连没连、最近一次请求）。
    // 没有机械手运动输出也没开机器人请求时 *pbHas = 假、返回空。只读通道状态与监听器记下的最近一次（不阻塞界面线程）
    QString robotStatusText(const QString& strStation, bool* pbHas) const;
    // 20261102 ZJH 第 2 刀 P2（U1：品种并进配方）：品种出口（setProductSink）去掉了——运行中不再切品种

private:
    // 20261010 ZJH 一个装配工位的全部接线
    struct Slot {
        QString                                     strStation;   // 工位名
        assembly::AssemblyDef                       def;          // 定义
        std::shared_ptr<assembly::AsmRuntime>       pRt;          // 运行时
        std::unique_ptr<assembly::AsmRunnerPort>    pRunPort;     // 运行口（借用运行器）
        std::unique_ptr<assembly::AsmTriggerHub>    pHub;         // 触发中枢
        std::shared_ptr<assembly::AsmSimStage>      pSim;         // 仿真平台
        std::shared_ptr<assembly::AsmSceneRenderer> pScene;       // 虚拟场景
        std::unique_ptr<ChannelWordIo>              pMotionIo;    // PLC 运动输出的字读写（20261014 ZJH Q11a 周期交换也用它）
        std::unique_ptr<ChannelWordIo>              pPlcIo;       // PLC 命令字的字读写
        std::unique_ptr<assembly::AsmPlcPoller>     pPoller;      // PLC 命令字轮询
        std::unique_ptr<TextLineIo>                 pRobotIo;     // 20261012 ZJH Q9a-T3 机械手运动输出的文本行读写
        std::unique_ptr<TextLineIo>                 pReqIo;       // 20261012 ZJH Q9a-T4 机器人请求的文本行读写
        std::unique_ptr<assembly::AsmRobotListener> pListener;    // 20261012 ZJH Q9a-T4 机器人请求监听（声明在中枢、读写之后：先于它们析构）
        std::unique_ptr<assembly::AsmIoListener>    pIoListener;  // 20261018 ZJH Q13e-T4 数字 I/O 触发（借装配器这一代的 IO 设备；声明在中枢之后：先于它析构）
    };
    Slot* slotOf(const QString& strStation) const;        // 20261031 ZJH 按工位名找在用的接线，没有返回空
    QString dataDirOf(const QString& strStation) const;   // recipes/assembly/<工位>

    std::shared_ptr<assembly::AsmRuntimeDirectory>  m_pDir;       // 运行时目录（与工具注册共用一份）
    QString                                         m_strRoot;    // 配方根
    assembly::AsmTriggerHub::MarkTrainedFn          m_fnMarkTrained;   // 20261106 ZJH 现场简化 P4：标定前核 Mark（build 时接给中枢）
    AssemblerPositionPort                           m_port;       // 位置端口（全部装配工位共用）
    std::vector<std::unique_ptr<Slot>>              m_vecSlots;   // 在用的接线
    std::vector<std::unique_ptr<Slot>>              m_vecRetired;  // 拆下来的接线：留到下一次 build（上一代运行器拆掉之后）才放，防在跑的工步拿着悬空指针
    QHash<QString, std::shared_ptr<assembly::AsmSceneRenderer>> m_mapScenes;   // prepare 建的虚拟场景（build 接给仿真平台）
    SolutionAssembler*                              m_pSa = nullptr;   // 挂了钩子的装配器
    QStringList                                     m_lstWarn;    // 告警（读坏的引擎变量 / 标定等）
    QHash<QString, QStringList>                     m_mapWarn;    // 20261011 ZJH Q2a-T8 工位 → 它的告警
};

// 20261010 ZJH 评审 I3：改拍照位置表的组合根那一跳（main 与用例共用一份）：
// 忙时拒（方案不动）→ 只换位置行（品种等取方案现行那份，applyPositionRows：改表、重生成主干、增删位置工位、记审计）→ 全量重装 → 收尾回调。
// 返回真 = 表已进方案（*pErr 非空时是附带的告警：重装没成）；返回假 = 没改成、方案原样
struct AsmTableApplyHooks {
    std::function<bool(QString* pErr)> fnReassemble;   // 全量重装（停链路 → 停装配器 → 装配；原来在跑的再起）
    std::function<void()>               fnAfter;        // 重装之后（运行画面重铺、留在这个装配工位上）
    // 20261104 ZJH P5-5 新建装配工位：方案里建好之后、重装之前（加工位框选了图片文件夹 / 单张图片：给名下位置工位带上来源）。只 createAssembly 叫
    std::function<void()>               fnBeforeReassemble;
};
// 20261031 ZJH 改拍照位置表：忙时拒，改完全量重装再回调，返回真表示已进方案
bool applyAssemblyTable(vision::Solution* pSol, const QString& strStation, const QVector<assembly::AsmPosition>& vecRows,
                        assembly::AsmTriggerHub* pHub, const AsmTableApplyHooks& hooks, QString* pErr);
// 20261011 ZJH Q2a-T11 改卡槽表的组合根那一跳（main 与用例共用一份；同改位置表）：忙时拒（方案不动）→ applySlotTable（改卡槽表、挂进位置工位 /
// 记录工位、记审计）→ 全量重装（记录工位增删了，运行器要换一套）→ 收尾回调。返回真 = 卡槽表已进方案（*pErr 非空时是附带的告警：重装没成）
bool applyAssemblySlots(vision::Solution* pSol, const QString& strStation, const QVector<assembly::AsmSlot>& vecSlots,
                        assembly::AsmTriggerHub* pHub, const AsmTableApplyHooks& hooks, QString* pErr);
// 20261011 ZJH Q2e-T4 新建 / 删除 / 改设置的组合根那一跳（向导用；main 与用例共用一份）：任一装配工位动作进行中拒（全量重装会把在跑的动作都中止；
// 方案不动、点名在忙的工位）→ 方案里改（AsmCreate：createAssemblyStation / removeAssemblyStation / applyAssemblySettings）→ 全量重装 → 收尾回调。
// pAsm 为空 = 没在跑（不查忙）。返回真 = 已进方案（*pErr 非空时是附带的告警：重装没成、卡槽跟着位置去掉了）；返回假 = 没改成、方案原样
bool createAssembly(vision::Solution* pSol, const QString& strName, const assembly::AssemblyDef& def, const AssemblyAssembler* pAsm,
                    const AsmTableApplyHooks& hooks, QString* pErr);
bool removeAssembly(vision::Solution* pSol, const QString& strName, const AssemblyAssembler* pAsm, const AsmTableApplyHooks& hooks, QString* pErr);  // 20261031 ZJH 删除装配工位，删完全量重装
bool applyAssemblyDef(vision::Solution* pSol, const QString& strName, const assembly::AssemblyDef& def, const AssemblyAssembler* pAsm,               // 20261031 ZJH 改装配工位设置，改完全量重装
                      const AsmTableApplyHooks& hooks, QString* pErr);
// 20261011 ZJH Q2e 评审 I2：方案 comm 段里能做字读写的通道名（向导「PLC · 通用映射」触发与「PLC」运动输出的候选）。
// ASCII 模板协议只收发文本、不能读写寄存器，不列；没写协议按缺省 modbusTcp；名字去首尾空白、空名跳过（同 CommConfig）。
// 20261012 ZJH Q9a-T3：文本协议（机械手）同样不能读写寄存器，也不列
QStringList asmWordChannels(const QJsonObject& comm);
// 20261012 ZJH Q9a-T3：方案 comm 段里的文本通道名（向导「机械手」运动输出的候选）；名字规则同上
QStringList asmTextChannels(const QJsonObject& comm);

// 20261102 ZJH 第 2 刀 P3（U1：品种并进配方；用户 11-02 拍 D2。评审：组合根不放业务逻辑，从 main.cpp 挪来）：另存为新配方时各装配工位的引擎变量——
// bCopy（照抄当前）= asmForkedVars：基准、补偿表、拾取示教照抄，EWMA 与每一拍的状态清掉；否则（全部缺省）写一份空的——不写的话新配方第一次打开时
// 运行时会把旧的品种文件迁进来（迁移只在文件不在时做），就不是「从空起」了。
// 源：pAsm 里这个工位装配上了、owner 就是 strFromPrefix → 运行时内存那份（可能还没落盘）；否则只读读盘（坏文件不另存 .bad——另存为不动源配方）；
// 源配方这份还不在（还没迁过的老数据）→ 读工位数据目录里旧的当前品种文件。写不进去的点名工位追加进 pWarn
void forkAssemblyRecipeVars(const vision::Solution& sol, const QString& strRecipesRoot, const QString& strFromPrefix, const QString& strToPrefix,
                            bool bCopy, const AssemblyAssembler* pAsm, QStringList* pWarn);

}   // namespace quartz::app
