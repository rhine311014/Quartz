#pragma once
// 20260914 ZJH HC7-T3/T4：主从的接线。把方案的 `link` 段变成一组活着的对象——
// 链路线程、工位执行器、从机代理、对时、件号汇总——并把它们接到本机已经装好的工位上。
//
// **为什么另起一个类而不是塞进 `SolutionAssembler`**：那个类已经很大了，而且它管的是
// 「相机 → 本机工位」这张图；主从管的是「工位在哪台机器上跑」。两件事的失败模式、
// 启停顺序、线程模型都不一样，混在一起之后没人敢动其中任何一半。
//
// ======================= 四条决定 =======================
// **① `role=standalone`（或者方案里压根没有 `link` 段）时什么都不建**，`build()` 直接返回真。
// 单机路径于是一行网络代码都不跑——这是「单机是主从的特例」最后落到组合根的那一步。
//
// **② 结果不抢 `SolutionAssembler` 的发布回调。** 本类暴露 `onRecord()`，由组合根在它
// 那条扇出链上调（界面那条链照旧）。抢过来的话运行画面就没图了。
//
// **③ 工位名对不上**（`executor: "slave:X"` 而 `link.slaves` 里没有 X，或者一个本机工位
// 没有装配出运行实例）**在 build() 当场失败并点名**，不留到运行期。
// 「方案推上去了但那一站什么都没发生」是现场最难查的一类故障。
//
// **④ 本类不自己起线程**：链路各自有一条（`LinkWorker`），而件号汇总的超时靠拥有者调
// `tick(nNowUs)`——无头主循环与界面定时器本来就有节拍，不必为它再开一条。
// =======================================================
#include "LinkConfig.h"
#include "LinkWorker.h"
#include "LocalExecutor.h"
#include "PartAggregator.h"
#include "PartSequencer.h"
#include "PlcPartSource.h"
#include "RemoteExecutor.h"
#include "SlaveAgent.h"
#include "SolutionAssembler.h"
#include "WorkerHost.h"
#include "TimeSync.h"
#include <QDeadlineTimer>   // 20260922 ZJH 换型窗口按单调时钟计时
#include <QHash>
#include <QMutex>
#include <QSet>   // 20261015 ZJH Q13b 评审 A-I3：欠推的链路名
#include <QStringList>
#include <QString>
#include <atomic>
#include <memory>
#include <vector>

namespace quartz::app {

// 20261031 ZJH 主从接线：把方案的 link 段变成链路、执行器、件号源与汇总等活对象，单机什么都不建
class LinkAssembler {
public:
    LinkAssembler();  // 20261031 ZJH 空的，build 时才按方案建
    ~LinkAssembler();  // 20261031 ZJH 停链路、拆执行器
    LinkAssembler(const LinkAssembler&) = delete;  // 20261031 ZJH 持有线程与回调，不许拷贝
    LinkAssembler& operator=(const LinkAssembler&) = delete;  // 20261031 ZJH 同上，不许拷贝赋值

    // 20260914 ZJH 按方案的 link 段装配。装配器必须**已经 build 过**——本机工位的运行实例
    // 要从它那里取。失败时内部回到「什么都没建」的状态，与 SolutionAssembler 的回滚同款
    bool build(const vision::Solution& solution, SolutionAssembler& assembler, QString* pErr);

    // 20261019 ZJH Q13f 评审 B-I2：bOpenStations = 起完就开从机的工位门（缺省；无头、用例）。产线起线（lineStart）传假、全部起来之后再 openStations()——
    // 门在装配器、装配工位、对位起来之前就开，主机的触发、改参会派到正在起（起不来时正在停）的工位上
    bool start(QString* pErr, bool bOpenStations = true);
    void stop();  // 20261031 ZJH 停链路线程与件号源，幂等
    // ======================= 20261018 ZJH Q13f-T3（设计 2026-10-18-quartz-q13f-master-slave-design R1、R2）=======================
    // 【从机侧】链路随装配起、随拆停：build() 之后调——起链路线程（监听），工位门关着（起线 start() 才开）。主机 / 单机什么都不做、回真。
    // 已经在跑的不重起（幂等）
    bool startEndpoint(QString* pErr);
    // 产线停（不重装）：从机只关工位门（等在途的触发 / 改参派完），链路照旧在——停着的从机主机也连得上；主机 = stop()。
    // 20261019 ZJH Q13f 评审 A-C2 / B-C1：从机停线还把件号作废（发号器撤回没对齐、代理记的最后件号清掉）
    // 重装（拆了重建）、退出、无头仍用 stop()
    void stopLine();
    // 20261019 ZJH Q13f 评审 B-I2：【从机侧】开工位门——产线起线全部成功之后调（主机 / 单机什么都不做）
    void openStations();
    bool stationsOpen() const;     // 20261018 ZJH 【从机侧】工位门开没开（主机 / 单机恒假）
    bool endpointRunning() const;  // 20261018 ZJH 有没有链路线程在跑（从机 = 监听着 / 在线；主机 = 链路起着）
    // 20261019 ZJH Q13f 评审 A-C2 / B-C1：【从机侧】各相机的发号器对齐着没有（相机名 → 对齐着；诊断与用例用，主机 / 单机为空）
    QHash<QString, bool> slavePartNumbering() const;
    // 20261018 ZJH Q13f-T3（设计 R3）：【从机侧】本机产线此刻的状态（状态码、状态位、出错原因），随心跳报给主机。主线程调（组合根在 stateChanged 时）；
    // 记下来跨重装保留，每一代的从机代理装好时补上。主机 / 单机只记不发
    void setLineStatus(int nCode, quint16 nBits, const QString& strError);
    // 20261018 ZJH Q13f-T3（设计 R4）：【从机侧】主机发来的 Control（Start / Stop / SwitchProduct）怎么办——**链路线程上调**，只许投递、不许等主线程。
    // build() 之前调（每一代的从机代理装好时接上）
    using ControlFn = link::SlaveAgent::ControlFn;
    void setControl(ControlFn fn) { m_fnControl = std::move(fn); }  // 20261019 ZJH 记下（跨重装保留）
    // 20261015 ZJH Q13a-T2 产线停机：停并清空（链路线程、件号源、执行器全拆），回到「什么都没建」——装配器随后拆掉工位与通道，
    // 这里先放手，不留指向它们的指针。之后只有重新 build 能回来
    void release();

    // 20260914 ZJH 推进件号汇总的超时。链路自己有线程，只有这一件要拥有者喂节拍
    void tick(qint64 nNowUs);

    // 20260914 ZJH 本机工位发布记录时，由组合根在扇出链上调进来。**任意线程**
    void onRecord(const vision::RunRecord& rec);

    link::LinkRole          role() const { return m_cfg.role; }  // 20261031 ZJH 本机角色：主机、从机或单机
    const link::LinkConfig& config() const { return m_cfg; }     // 20261031 ZJH 当前装配用的 link 段配置
    bool                    isActive() const { return m_cfg.role != link::LinkRole::Standalone; }  // 20261031 ZJH 不是单机才算主从在用
    // 20261015 ZJH Q13a 评审 A-I1：【主机侧】有没有派给从机的工位——本机零工位、工位全派给从机的纯主机，装配器里一个工位都没有，
    // 产线运行时要据此判「有工位」（否则停在未装配、整条主从线起不来）。从机 / 单机恒假
    bool                    hasRemoteStations() const;

    // ======================= 推送出口（2026-09-14 界面线要的）=======================
    // 20260914 ZJH 为什么不能只给 getter：链路四档里 **`Handshaking` 可能只存在几百毫秒**，
    // 而那恰恰是排查「为什么上不了线」最有用的一档——界面轮询要么太密（白烧）要么太疏（漏掉它）。
    // 状态**转变**这件事只有我这边知道得准，所以由我推。
    //
    // 三条约定（与本仓既有的 `RecordPublisher` / `CameraSupervisor::StateFn` 同款）：
    //   ① **在任意线程上被调**——链路状态来自各链路线程，件号错位来自收心跳的那条线程；
    //   ② 参数一律**值语义**，不传引用到我内部的容器；
    //   ③ 回调里**别做耗时的事**——它跑在链路线程上，堵住了心跳就跟着晚。
    //      界面那边照 `SignalBridge` / `AlarmBridge` 的老路子转投主线程即可（那一半归界面线）。
    using LinkStateFn = std::function<void(const QString& strLink, link::SessionState state)>;
    void setLinkStateFn(LinkStateFn fn) { m_linkStateFn = std::move(fn); }  // 20261031 ZJH start 之前接上

    // 20260914 ZJH 件号错位。**这是本模块最要紧的一条推送**：件号一旦错位，每条记录看着
    // 都正常、汇总照样凑齐，只是凑的是别的件的数据——它能安安静静流一整班。
    // bAligned=false 是出事，true 是复位对齐之后恢复
    using PartAlignFn = std::function<void(const QString& strStation, bool bAligned, const QString& strWhy)>;
    void setPartAlignFn(PartAlignFn fn) { m_partAlignFn = std::move(fn); }  // 20261031 ZJH start 之前接上

    // 20260914 ZJH HC10：**两台机方案不一致**。bMatched=false 是出事（从机跑的不是主机以为的
    // 那份方案，那一站的记录从此被丢弃、汇总按缺席判），true 是从机换回同一份之后恢复。
    // 与件号错位不同，这条**不需要人工复位**：恢复的依据是从机报上来的指纹本身变了，
    // 没有任何故障被抹平。任意线程（收心跳/收记录的那条链路线程）
    using FlowMatchFn = std::function<void(const QString& strStation, bool bMatched, const QString& strWhy)>;
    void setFlowMatchFn(FlowMatchFn fn) { m_flowMatchFn = std::move(fn); }  // 20261031 ZJH start 之前接上

    // 20260914 ZJH 主机侧：全线判定出来时回调。**在汇总线程上被调**（谁 tick 谁的线程），
    // 界面那边必须像 SignalBridge 那样转投主线程，不能直接动部件。
    // 不接也没关系：本类内部**总会**把判定记一条日志（见 .cpp 的 logVerdict）——
    // 一件的全线结论是这一整套的最终产物，算出来却谁也看不见是不可接受的
    void setVerdictSink(link::PartAggregator::VerdictFn fn);

    link::IStationExecutor* executor(const QString& strStation);  // 20261031 ZJH 按工位名取执行器，没有返回空

    // ================= 20260922 ZJH 配方层 P4：从机跟着主机换配方 =================
    // 用户 09-22 追加的要求：「**从机也要用配方切换**」。
    //
    // 架构设计 §8.2 早就把职责裁定好了——「方案文件：主机是唯一真值、从机缓存本机工位那一份带
    // 版本戳」「运行画面与换型：主机有、从机无」。而 `PushFlowMsg` 的字段 {工位, flowJson, 版本戳}
    // 与那一行**逐字对应**：编解码、PLC 算子拦截（flowAllowedOnSlave）、参数规格闸（setPushGate）、
    // 用例全都在，`src/05主从/README.md` 自认缺的只是「谁去调 pushFlow——生产代码里一处都没有」。
    // 所以下面两件不是新机制，是**把已经设计好却没接的线接上**。
    //
    // 顺带说明今天的实情：主机一换配方，`build()` 会按新配方重算这一站的期望指纹，而从机还跑着
    // 自己那份旧的——指纹对不上 → 记录逐条丢弃 + 停线。**所以在这件事接通之前，
    // 带从机的产线根本不能用换型**。这是现存缺陷，不是本次引入的。

    // 20260922 ZJH 【从机侧】收到主机推来的流程之后干什么。**注入而不是自己实现**：
    // 换流程等于「改本机方案 → 重装配」，重装配要停工位、重建相机、重配通道池，
    // 那是组合根的事（main.cpp 里 assembleOnly 就是现成的那一段），在这里抄一遍必然走歪。
    // 与 `LocalExecutor::FlowApplyFn` 同一个签名，build() 时逐个装到各工位的 LocalExecutor 上。
    // **必须在 build() 之前调**：build() 才是把它装下去的时刻
    using FlowApplyFn = link::LocalExecutor::FlowApplyFn;
    void setFlowApply(FlowApplyFn fn) { m_fnFlowApply = std::move(fn); }  // 20261031 ZJH build 之前接上

    // 20260922 ZJH 【主机侧】把当前方案里**每个远程工位**的流程推给对应从机。
    // 换配方成功之后调一次，从机上线那一刻也调一次（新连上来的从机要立刻对齐）。
    // 返回推成功的工位数；推失败的工位名进 pFailed（调用方要把它摆到界面上——
    // 推失败意味着那一站还在按旧配方跑，是必须让人知道的事）
    int pushFlowToSlaves(const vision::Solution& solution, QStringList* pFailed = nullptr);

    // 20260922 ZJH 换型窗口有多长（毫秒）。缺省 20 秒——够从机停机 + 改方案 + 重装配 + 重算指纹了。
    //
    // **按时间而不是按次数**，这一点是复审时改过来的。第一版写的是「容忍 N 次指纹对不上」，
    // 看着等价，其实不是：调用 noteFlowVersion 的有两条路——心跳（每 500 ms 一次）和
    // **记录被丢弃**（每一帧都可能一次）。相机 5 fps 跑着的时候，40 次的额度几秒就烧完了，
    // 窗口远短于预期，从机还没换完就被判停线。时间到就是时间到，与帧率无关
    void setFlowSwitchGraceMs(int nMs) { m_nFlowSwitchGraceMs = qMax(0, nMs); }
    // 20261015 ZJH Q13a：【主机侧】换型之后登记「欠一次推送」——链路下一次上线时（tick 认出那一拍）把这一代方案里各远程工位的流程推给对应从机。
    // 为什么不在换型后当场推：停着换型时链路没起（Q13a 起停着换完仍停着），当场推必失败；在跑时换型链路刚重启，推送可能在会话上线前被丢。
    // 已经在线的链路当场推。只在主线程调（与 tick 同一条线程）
    void requestFlowPush();
    // 20261015 ZJH 上线补推失败（PLC 算子不许下放、参数规格不兼容、链路断）：那一站还在按旧配方跑——组合根进报警台账（主线程调）
    using FlowPushFailedFn = std::function<void(const QString& strStation, const QString& strWhy)>;
    void setFlowPushFailedFn(FlowPushFailedFn fn) { m_fnFlowPushFailed = std::move(fn); }  // 20261031 ZJH 主线程上接
    int  flowSwitchGraceMs() const { return m_nFlowSwitchGraceMs; }                        // 20261031 ZJH 换型窗口长度（毫秒）
    // ============================================================================
    QStringList             executorNames() const;
    // 20260914 ZJH 诊断用：每条链路当前在不在线。界面的「从机离线」红点靠它
    QHash<QString, link::SessionState> linkStates() const;

    // 20260914 ZJH HC8：件号源的统计（漏件数、读失败数……）。没配件号源时全零。
    // **漏件数必须能上屏**——漏了而没人知道，等于给一批没检过的件盖了合格章
    link::PlcPartSource::Stats partStats() const;
    // 20260914 ZJH 触发失败的累计次数：工位没跑起来、从机离线，都算。与漏件是两码事——
    // 漏件是「这一件本线根本没收到」，触发失败是「收到了但那一站没接住」
    quint64 triggerFailures() const;

    // 20260914 ZJH 这个工位是不是由**件号源**在驱动。无头那条循环靠它避开重复触发——
    // 它自己也会软触发本机的 Software 工位，两边同时驱动的话那一站每轮跑两次：
    // 一次带着 PLC 件号，一次件号为 0（汇总对 0 的约定是「未知」，那一条会被整条扔掉），
    // 现场看到的是「节拍莫名其妙翻倍，而且一半的结果没进统计」
    bool drivesStation(const QString& strStation) const;

    // ======================= HC9：硬触发件号对齐 =======================
    // 20260914 ZJH 显式复位对齐（架构文档 §8.6「偏差超过 1 立即报警**并要求复位**」）。
    // **偏差超限时本类绝不自动重发对齐**——那会把一次真故障（相机多打了一下或漏打了一下）
    // 悄悄抹平，而抹平之后每条记录看着都正常、汇总照样「凑齐」，只是凑的是别的件的数据。
    // 那是这一整套里最安静也最贵的一种错。自动做的只有一处：链路**首次上线**时建立基准
    // 20261019 ZJH Q13f 评审 A-C2 / B-C1：从机链路常驻之后改为「这一会话里从机开始出帧」那一拍——上线后的第一拍心跳（从机在连续运行，或没报产线状态），
    // 以及从机报的产线变成连续运行的那一拍（见 .cpp 的 onSlaveHeartbeat）。偏差超限时照旧绝不自动重发
    void realignParts();

    // 20261031 ZJH 件号对齐的累计统计
    struct PartAlignStats {
        quint64 nBasesSent   = 0;   // 发出去过几次对齐
        quint64 nDriftAlarms = 0;   // 偏差超限报过几次警
        quint64 nMisaligned  = 0;   // 当前有几个工位处在失准状态
    };
    PartAlignStats alignStats() const;  // 20261031 ZJH 件号对齐统计的快照，任意线程
    // 20260914 ZJH 这个工位的件号现在可不可信。失准之后**照常收结果**（不擅自改判定语义），
    // 但这个标志与告警日志会让人知道那一段的数据是可疑的
    bool partAligned(const QString& strStation) const;

    // ======================= HC10：方案版本戳 =======================
    struct FlowMatchStats {
        quint64 nMismatchAlarms     = 0;   // 报过几次「方案文件不一致」（HC10）
        quint64 nSpecMismatchAlarms = 0;   // 报过几次「算子参数规格不一致」（HC11）
        quint64 nMismatched         = 0;   // 当前有几个远程工位不可信（方案或规格任一不一致）
        quint64 nStaleRecords       = 0;   // 被丢掉的记录条数（两种原因合计）
    };
    FlowMatchStats flowStats() const;      // 20261031 ZJH 方案一致性统计的快照，任意线程
    // 20260914 ZJH 这个远程工位跑的是不是主机以为的那份方案、**而且**算子参数规格也一致。
    // 两者任一不成立都为假——对界面来说是同一件事：这一站的结果现在不可信。不是远程工位 ⇒ 恒真
    bool flowMatched(const QString& strStation) const;

    // ======================= HC12：停线闸 =======================
    // 20260914 ZJH 用户 2026-09-14 裁定：机器发现「自己给出的数据可能是错的」⇒ **默认停线 + 要求人工复位**。
    // 「停线」在代码里是三件事：
    //   ① **件号源不再驱动工位**——新到的件一件都不触发，计进 nPartsSkipped（它们没检过，谁也别给它们盖章）；
    //   ② 配了 `link.holdOutput` 就把那个字写给 PLC——这才是传送带真正会停的原因，软件自己停不了传送带；
    //   ③ 推给界面（setLineHoldFn）。
    // 触发条件 = 件号错位 / 方案文件不一致 / 算子参数规格不一致，任一（三者都是「错数据」）；另有手工停线。
    // **放行只走 resetLine()，而且原因没清干净不许放行**：报警只在变化时报一次，放了行而原因还在，
    // 下一次就不会再报——那等于把闸拆了。
    // 停线**不**停工位线程、不停链路：相机继续出帧、从机继续上报，只是主机不再给新件发触发、
    // 不再给任何件盖章。停线程会让复位变成重启，而现场复位的常态是「查明原因、按一下」。
    struct HoldStats {
        quint64 nHolds          = 0;   // 进入停线几次
        quint64 nReleases       = 0;   // 人工放行几次
        quint64 nPartsSkipped   = 0;   // 停线期间到了却没触发的件数
        quint64 nOutputFailures = 0;   // 停线信号没写进 PLC 的次数——这个数不为 0 时软件以为停了线而传送带还在走
    };
    bool      lineHeld() const { return m_bHeld.load(); }   // 任意线程
    QString   holdReason() const;                           // 当前全部原因，一句话
    HoldStats holdStats() const;  // 20261031 ZJH 停线统计的快照
    // 20260914 ZJH 停线 / 放行时推。任意线程（收心跳的链路线程、件号源线程、调 resetLine 的那条线程）
    using LineHoldFn = std::function<void(bool bHeld, const QString& strWhy)>;
    void setLineHoldFn(LineHoldFn fn) { m_lineHoldFn = std::move(fn); }  // 20261031 ZJH start 之前接上
    // ======================= 20261018 ZJH Q13f-T4（设计 2026-10-18-quartz-q13f-master-slave-design R5–R7、R9）=======================
    // 【主机侧】从机最近一份心跳里的产线状态。老版本从机不带、离线、刚上线还没心跳 = 不知道
    struct SlaveLine {
        bool    bKnown = false;   // 20261018 ZJH 知道没有
        int     nCode = 0;        // 20261018 ZJH 状态码（lineStateCode）；20261019 ZJH Q13f 评审 A-M3：组合根报不含接管的那一份（接管看状态位）
        quint16 nBits = 0;        // 20261018 ZJH 状态位（lineStatusBits）
        QString strError;         // 20261018 ZJH 出错原因
        bool operator==(const SlaveLine&) const = default;   // 20261018 ZJH 逐字段（变了才推）
    };
    QHash<QString, SlaveLine> slaveLines() const;   // 20261018 ZJH 链路名 → 从机产线状态（快照，任意线程）
    // 20261018 ZJH 从机产线状态变了就推（链路线程上调——收心跳、链路状态变化时；值语义，回调里别做耗时的事）
    // 20261019 ZJH Q13f 评审 A-I2：停链路时（stop / 重装 / 停机）在调用的那条线程上再推一次「不知道」——链路线程停了不会再推
    using SlaveLineFn = std::function<void(const QString& strLink, const SlaveLine& line)>;
    void setSlaveLineFn(SlaveLineFn fn) { m_fnSlaveLine = std::move(fn); }  // 20261019 ZJH start() 之前接
    // 20261018 ZJH 【主机侧】给在线的从机发一条 Control（"Stop" 等），等各链路出站队列送完（最多 nMaxWaitMs），返回发给了几台。
    // **主线程调**（停线之前、退出之前）；不是主机 / 链路没起 / 都离线：0（离线的不补，下次主机起线时对账把它带起来）
    // 20261019 ZJH Q13f 评审 B-I7 / A-M8 / B-M9：实际等的是各台从机的应答追上（出站队列空还不够：停链路用 abort，对端没读走的会被 RST 冲掉），返回**应答了**的台数；
    // Stop 不发给已知停着（不在跑、不忙）且近 setStartRetryMs 内没发过 Start 的从机（发了只是让它记一条「没在运行」）。发 "Stop" 同时关掉对账，直到下一次 start()
    int  sendControlToSlaves(const QString& strAction, int nMaxWaitMs);
    // 20261018 ZJH 【主机侧】对账时同一台从机两次 Start 至少隔多久（缺省 2000 ms；从机起相机要时间，起到一半的心跳可能还是就绪）。用例压短
    void setStartRetryMs(int nMs) { m_nStartRetryMs = qMax(0, nMs); }

    // 20260914 ZJH 手工停线（界面的「停线」按钮，或上位机要求）。不受 stopLineOnError 开关管——
    // 那个开关管的是「机器自己发现错数据要不要停」，人按下去的一定要停。同样要 resetLine 才放行
    void holdLine(const QString& strWhy);
    // 20260914 ZJH 人工复位 = 重新对齐件号 + 放行。件号错位与手工停线由这一下清掉；
    // 方案 / 规格不一致得等从机真的换回同一份（那两条原因由从机报上来的指纹自己清），
    // 没清干净就拒绝放行并在 pErr 里说明还剩什么——按了按钮没反应比按了没用更糟，所以要说
    bool resetLine(QString* pErr);

private:
    void clearAll();  // 20261031 ZJH 拆掉本代建的全部对象，回到什么都没建
    bool buildMaster(const vision::Solution& solution, SolutionAssembler& assembler, QString* pErr);  // 20261031 ZJH 主机侧装配：远程执行器、链路、件号源与汇总
    bool buildSlave(const vision::Solution& solution, SolutionAssembler& assembler, QString* pErr);   // 20261031 ZJH 从机侧装配：本机执行器、代理与发号器
    // 20260914 ZJH 本机工位建一个 LocalExecutor 并登记。两侧共用：主机的本机工位与
    // 从机的本机工位走的是同一段代码，这正是 T5 那个接口存在的意义
    bool addLocalStation(const vision::StationDef& def, SolutionAssembler& assembler, QString* pErr);

    // 20260914 ZJH 一条链路连着的全部东西。远程执行器与对时都归它，因为它们的
    // `dispatch`/`tick` 必须跑在那条链路自己的线程上
    struct LinkSlot {
        QString                                        strName;  // 20261031 ZJH 链路名
        // 20260914 ZJH HC9：上一拍看到的状态，用来认出「刚上线」这个瞬间——
        // 那是唯一一处自动发件号对齐的地方
        link::SessionState                             lastState = link::SessionState::Offline;
        std::unique_ptr<link::LinkWorker>              pWorker;      // 20261031 ZJH 这条链路的收发线程
        std::unique_ptr<link::TimeSync>                pTimeSync;    // 20261031 ZJH 这条链路的对时
        std::vector<link::RemoteExecutor*>             vecRemotes;   // 指向 m_vecExecutors 里的那些
        // 20261018 ZJH Q13f-T4：从机回来的应答里最大的序号（链路线程写；链路状态一变清零——新会话序号从头数）。
        // 主机停线前发 Stop 要等它追上 Stop 那一帧的序号：链路关连接用 abort，对端还没读走的数据会被 RST 冲掉
        // 20261019 ZJH Q13f 评审 B-M7：序号只在链路线程重起时从 1 数，同一线程里断线重连是接着数的——清零照样无害（新会话的应答只会更大）
        std::atomic<quint32>                           nLastAckSeq{0};
        // 20261019 ZJH Q13f 评审 A-C2 / B-C1（HC9）：下面两个只在这条链路的线程上读写（链路状态回调、收心跳都在那条线程上），不用锁
        bool                                           bBaseAwait = false;      // 20261019 ZJH 刚上线：等这一会话的第一拍心跳再定要不要立件号基准
        bool                                           bSlaveRunning = false;   // 20261019 ZJH 上一拍心跳里从机在不在连续运行（认上升沿）
    };

    // 20260914 ZJH HC8：一个件号到了，驱动谁。**只驱动 Software / Comm 触发的工位**——
    // Continuous 与 Hardware 是相机自己出帧，主机再软触发一次就是平白多跑一轮
    void onPart(quint64 nPartNo, qint64 nAtUs);
    // 20260914 ZJH 全线判定落日志。OK 走 Info、NG 走 Warn，并**点名**哪些工位没到、
    // 哪些判了不合格——「没检」与「检出不合格」绝不能显示成同一个红（架构文档 §16-4 的原话）
    static void logVerdict(const link::PartVerdict& v);
    class PartWorker;   // 件号源自己那条线程，定义在 .cpp 里

    link::LinkConfig                                    m_cfg;  // 20261031 ZJH 本代方案的 link 段
    std::unique_ptr<link::PartAggregator>               m_pAggregator;  // 20261031 ZJH 主机侧的件号汇总
    std::unique_ptr<link::PlcPartSource>                m_pPartSource;  // 20261031 ZJH 主机侧的 PLC 件号源
    std::unique_ptr<foundation::WorkerHost>             m_pPartHost;    // 20261031 ZJH 件号源所在的线程宿主
    // 20260914 ZJH 主机驱动型工位（触发模式是 Software / Comm 的那些），本机与远程都在里面
    std::vector<link::IStationExecutor*>                m_vecMasterDriven;
    std::atomic<quint64>                                m_nTriggerFailures{0};  // 20261031 ZJH 触发失败累计次数

    // ---- HC9：硬触发件号对齐 ----
    void onSlaveHeartbeat(LinkSlot* pSlot, const link::HeartbeatMsg& hb);   // 20261019 ZJH Q13f 评审：带链路槽（件号基准认这条链路的上升沿）
    // ---- 20261018 ZJH Q13f-T4：从机产线状态与对账 ----
    void noteSlaveLine(const QString& strLink, const SlaveLine& line);   // 20261018 ZJH 记下；变了就推（链路线程）
    bool remoteMayTrigger(const QString& strLink, QString* pErr) const;  // 20261018 ZJH 远程工位的触发闸（件号源线程；不知道 = 照发）
    bool sendControl(LinkSlot* pSlot, const QString& strAction, QString* pErr);   // 20261018 ZJH 往这条链路发一条 Control（入出站队列）
    bool slaveKnownIdle(const QString& strLink, qint64 nNowUs) const;   // 20261019 ZJH Q13f 评审 B-M9：已知停着、最近没发过 Start（Stop 不用发；主线程）
    void sendSlotPartBases(LinkSlot* pSlot);   // 20261019 ZJH Q13f 评审 A-C2 / B-C1：给这条链路上要盯件号的远程工位立基准（链路线程上调：直发）
    void resetSlavePartNumbering();            // 20261019 ZJH Q13f 评审 A-C2 / B-C1：【从机侧】发号器撤回没对齐（之后的帧盖 0 = 未知）、代理记的最后件号清掉
    // 20261019 ZJH Q13f 评审 A-I2 / B-I3：停各链路线程；停之前在跑的推一次「离线」（主机再把那头从机的产线状态清成不知道）——
    // 链路线程停了不会再推，状态条会一直停在「已上线 · 运行中」
    void stopLinkWorkers();
    mutable QMutex                                      m_slaveMutex;      // 20261018 ZJH 护 m_mapSlaveLines
    QHash<QString, SlaveLine>                           m_mapSlaveLines;   // 20261018 ZJH 链路名 → 从机产线状态（按名跨重装；链路状态一变就清成不知道）
    QHash<QString, qint64>                              m_mapLastStartUs;  // 20261018 ZJH 链路名 → 上次对账发 Start 的时刻（主线程）
    SlaveLineFn                                         m_fnSlaveLine;     // 20261018 ZJH 见 setSlaveLineFn
    int                                                 m_nStartRetryMs = 2000;   // 20261018 ZJH 见 setStartRetryMs
    void sendPartBase(const QString& strStation, quint64 nNextPartNo);            // 20261031 ZJH 给一个工位发件号对齐基准
    // ---- HC10：方案版本戳 ----
    // 20260914 ZJH 从机报来（心跳或记录上）某工位的方案指纹，与主机自己那份比，
    // 只在**变化**时记日志与推送——一个工位只报一次，直到它变回来
    void noteFlowVersion(const QString& strStation, const QString& strLink, quint32 nGot);
    // ---- HC11：参数指纹 ----
    // 20260914 ZJH 链路刚上线时，拿对端报的算子签名表与主机自己的比，逐个远程工位判
    void checkToolSpecs(LinkSlot* pSlot);
    // 20261015 ZJH Q13a：把这条链路上各远程工位的流程（本代方案里的）推给从机、开换型窗口；失败的回调报出去
    void pushSlotFlows(LinkSlot* pSlot);
    // 20261015 ZJH Q13b 评审 A-I3：欠着流程推送的链路名（上线那一拍推）。**放在装配器这一层、不随 clearAll 清**——
    // 原来挂在每一代的链路槽上，停着换型之后、起线之前任何一次重装 / 释放（卸载、同号准备、复位、编辑器应用、启动前补欠装）都把它连槽一起清掉，
    // 起线后从机还跑旧流程、指纹不一致停线，且没有自动补推。推过了（不论成败）才去掉；换了角色（不再是主机）整个清空
    QSet<QString>                                       m_setPushOwed;
    // 20261015 ZJH 推出去了就给这一站开换型窗口（pushFlowToSlaves 与上线补推共用）
    void openFlowSwitchGrace(const QString& strStation);
    // 20260914 ZJH 两类「不可信」共用一条推送：方案文件不一致（HC10）与算子规格不一致（HC11）。
    // 各自只在**变化**时报；推给界面的 bMatched 是**合起来**的结论（两者都一致才为真），
    // 否则一边恢复了、另一边还坏着，界面会先看到一句「恢复」
    enum class TrustKind { Flow, Spec };
    void noteTrust(const QString& strStation, const QString& strLink, TrustKind kind, bool bMatched, const QString& strDetail);  // 20261031 ZJH 记一次可信与否的变化，变了才报
    bool stationTrustedLocked(const QString& strStation) const;  // 20261031 ZJH 这个工位此刻可不可信，调用方已持锁
    // 20260914 ZJH 主机侧：本机装着的每个算子的参数签名表（装配期从算子表算一次，之后只读）
    link::ToolSpecMap                                   m_mapLocalToolSpecs;
    // 20260914 ZJH 主机侧：远程工位 → 它的流程用到的算子类型（只比交集）
    QHash<QString, QSet<QString>>                       m_mapStationTools;
    // 20260914 ZJH 主机侧：远程工位 → 算子规格是不是一致。受 m_alignMutex 保护
    QHash<QString, bool>                                m_mapSpecMatched;
    // ---- HC12：停线闸 ----
    // 20260914 ZJH 加一条原因（键形如 "件号:工位甲" / "方案:工位甲" / "规格:工位甲" / "手工"）。
    // 首次进入停线时挂起 PLC 写、记 Error；之后每添一条只更新推给界面的那句话。
    // bForce = 不看 stopLineOnError（手工停线用）
    void addHoldReason(const QString& strKey, const QString& strWhy, bool bForce = false);
    // 20260914 ZJH 只清原因，**不放行**——放行只走 resetLine
    void dropHoldReason(const QString& strKey);
    QString joinHoldReasonsLocked() const;  // 20261031 ZJH 拼全部停线原因，调用方已持锁
    // 20260914 ZJH 件号源线程上每拍调一次：有待写的停线信号就写给 PLC。写失败下一拍重试并计数
    void flushHoldOutput();
    mutable QMutex                                      m_holdMutex;               // 20261031 ZJH 护停线原因与统计
    QHash<QString, QString>                             m_mapHoldReasons;          // 20261031 ZJH 原因键到原因文字
    std::atomic<bool>                                   m_bHeld{false};            // 20261031 ZJH 此刻停没停线
    std::atomic<int>                                    m_nHoldOutputPending{0};   // 0 无 / 1 写停 / 2 写行
    HoldStats                                           m_holdStats;               // 20261031 ZJH 停线统计
    LineHoldFn                                          m_lineHoldFn;              // 20261031 ZJH 停线推送回调
    comm::CommPool*                                     m_pCommPool = nullptr;     // 归 SolutionAssembler 所有，与件号源同一条借用关系
    // 20260914 ZJH 主机侧：工位 → 主机方案里这一站的指纹。装配期写、之后只读，不用锁
    QHash<QString, quint32>                             m_mapFlowExpected;
    FlowApplyFn                                         m_fnFlowApply;   // 20260922 ZJH 见 setFlowApply
    // 20260922 ZJH **换型窗口**：刚把新流程推给某一站之后，从机要花一点时间停机、改方案、
    // 重装配、再重算指纹。这段时间里它心跳上报的还是**旧**指纹，与主机刚算出来的新指纹对不上。
    // 不管这件事的话，每次换配方都会当场把整条线停住——而那恰恰是换型正常工作的表现。
    // 做法：推完给这一站记一个「还能容忍几次对不上」的额度，对上了就清零并照常报「一致」；
    // 额度用完仍然对不上，就**照旧停线**——一台悄悄没换过去的从机比停线危险得多
    // 20260922 ZJH 换型窗口的截止时刻，按工位。QDeadlineTimer 用的是**单调时钟**，
    // 改系统时间不会让窗口提前到期或永不到期。
    // **受 m_alignMutex 保护**——复审时发现的真缺陷：写它的 pushFlowToSlaves 在主线程
    // （recipeChanged 那条连接），读改它的 noteFlowVersion 在链路线程（记录丢弃：buildMaster 里的 setStaleRecordSink 回调；心跳：onSlaveHeartbeat），
    // 而旁边同类的 m_mapFlowMatched 一直是加锁的（noteTrust 里）。QHash 上的读写竞争会损坏容器
    QHash<QString, QDeadlineTimer>                      m_mapFlowSwitchGrace;
    QHash<QString, QByteArray>                          m_mapRemoteFlowJson;   // 20261015 ZJH Q13a：本代方案里各远程工位的流程（紧凑 JSON，上线补推用；主线程读写）
    FlowPushFailedFn                                    m_fnFlowPushFailed;    // 20261015 ZJH Q13a：上线补推失败
    int                                                 m_nFlowSwitchGraceMs = 20000;   // 20260922 ZJH 见 setFlowSwitchGraceMs
    // 20260914 ZJH 主机侧：远程工位 → 现在跑的是不是同一份。受 m_alignMutex 保护
    QHash<QString, bool>                                m_mapFlowMatched;
    FlowMatchStats                                      m_flowStats;                    // 20261031 ZJH 方案一致性统计
    FlowMatchFn                                         m_flowMatchFn;                  // 20261031 ZJH 方案一致性推送回调
    // 20260914 ZJH 从机侧：相机名 → 发号器。按**相机**分而不是按工位——一次触发一件，
    // 一台相机喂几个工位时那几个工位拿同一个号
    QHash<QString, std::shared_ptr<link::PartSequencer>> m_mapSequencers;
    // 20260914 ZJH 从机侧：工位 → 它用的那些相机（PartBase 按工位寻址，发号器按相机分）
    QHash<QString, QStringList>                         m_mapStationCameras;
    // 20260914 ZJH 主机侧：哪些工位要盯件号（硬触发的远程工位），以及它们现在准不准
    QHash<QString, bool>                                m_mapPartAligned;
    mutable QMutex                                      m_alignMutex;  // 20261031 ZJH 护件号对齐与一致性的几张表
    PartAlignStats                                      m_alignStats;  // 20261031 ZJH 件号对齐统计
    std::atomic<quint64>                                m_nCurrentPartNo{0};  // 20261031 ZJH 主机侧最近一个件号
    LinkStateFn                                         m_linkStateFn;        // 20261031 ZJH 链路状态推送回调
    PartAlignFn                                         m_partAlignFn;   // 20261031 ZJH 件号错位推送回调
    std::unique_ptr<link::SlaveAgent>                   m_pAgent;        // 只有从机侧有
    // ---- 20261018 ZJH Q13f-T3：从机侧跨重装保留的东西（不随 clearAll 清）----
    ControlFn                                           m_fnControl;     // 20261018 ZJH 主机的 Control 怎么办（见 setControl）
    mutable QMutex                                      m_lineMutex;     // 20261018 ZJH 护下面四个（主线程写；装配时读）
    bool                                                m_bHasLineStatus = false;   // 20261018 ZJH 设过没有
    int                                                 m_nLineCode = 0;            // 20261018 ZJH 状态码
    quint16                                             m_nLineBits = 0;            // 20261018 ZJH 状态位
    QString                                             m_strLineError;             // 20261018 ZJH 出错原因
    std::vector<std::unique_ptr<link::IStationExecutor>> m_vecExecutors;            // 20261031 ZJH 全部执行器，本机与远程都在
    QHash<QString, link::IStationExecutor*>             m_mapExecutors;  // 工位名 → 执行器
    // 20260914 ZJH 本机那些单独再存一份：onRecord 要把记录喂回给它们，而那是
    // LocalExecutor 才有的入口。另存一张表比 dynamic_cast 便宜，也少一处要想「这是不是本机的」
    QHash<QString, link::LocalExecutor*>               m_mapLocals;
    std::vector<std::unique_ptr<LinkSlot>>              m_vecLinks;  // 20261031 ZJH 本代的全部链路槽
    bool                                                m_bStarted = false;  // 20261031 ZJH 起了没有
    // 20261019 ZJH Q13f 评审 A-C1 / B-C2：【主机侧】对账开着没有——起线开；发过 Stop、停链路、重装就关，直到下一次 start()。
    // 不能只看 m_bStarted：优雅停止等动作的那几秒链路还在、m_bStarted 还真，从机停下报就绪就又被对账拉起来
    bool                                                m_bReconcile = false;
    bool                                                m_bQuietStop = false;   // 20261019 ZJH Q13f 评审：析构里停链路时不推状态（只在主线程读写）
};

}
