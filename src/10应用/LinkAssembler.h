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
#include "PlcPartSource.h"
#include "RemoteExecutor.h"
#include "SlaveAgent.h"
#include "SolutionAssembler.h"
#include "WorkerHost.h"
#include "TimeSync.h"
#include <QHash>
#include <QString>
#include <atomic>
#include <memory>
#include <vector>

namespace quartz::app {

class LinkAssembler {
public:
    LinkAssembler();
    ~LinkAssembler();
    LinkAssembler(const LinkAssembler&) = delete;
    LinkAssembler& operator=(const LinkAssembler&) = delete;

    // 20260914 ZJH 按方案的 link 段装配。装配器必须**已经 build 过**——本机工位的运行实例
    // 要从它那里取。失败时内部回到「什么都没建」的状态，与 SolutionAssembler 的回滚同款
    bool build(const vision::Solution& solution, SolutionAssembler& assembler, QString* pErr);

    bool start(QString* pErr);
    void stop();

    // 20260914 ZJH 推进件号汇总的超时。链路自己有线程，只有这一件要拥有者喂节拍
    void tick(qint64 nNowUs);

    // 20260914 ZJH 本机工位发布记录时，由组合根在扇出链上调进来。**任意线程**
    void onRecord(const vision::RunRecord& rec);

    link::LinkRole          role() const { return m_cfg.role; }
    const link::LinkConfig& config() const { return m_cfg; }
    bool                    isActive() const { return m_cfg.role != link::LinkRole::Standalone; }

    // 20260914 ZJH 主机侧：全线判定出来时回调。不接的话判定只进日志
    void setVerdictSink(link::PartAggregator::VerdictFn fn);

    link::IStationExecutor* executor(const QString& strStation);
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

private:
    void clearAll();
    bool buildMaster(const vision::Solution& solution, SolutionAssembler& assembler, QString* pErr);
    bool buildSlave(const vision::Solution& solution, SolutionAssembler& assembler, QString* pErr);
    // 20260914 ZJH 本机工位建一个 LocalExecutor 并登记。两侧共用：主机的本机工位与
    // 从机的本机工位走的是同一段代码，这正是 T5 那个接口存在的意义
    bool addLocalStation(const vision::StationDef& def, SolutionAssembler& assembler, QString* pErr);

    // 20260914 ZJH 一条链路连着的全部东西。远程执行器与对时都归它，因为它们的
    // `dispatch`/`tick` 必须跑在那条链路自己的线程上
    struct LinkSlot {
        QString                                        strName;
        std::unique_ptr<link::LinkWorker>              pWorker;
        std::unique_ptr<link::TimeSync>                pTimeSync;
        std::vector<link::RemoteExecutor*>             vecRemotes;   // 指向 m_vecExecutors 里的那些
    };

    // 20260914 ZJH HC8：一个件号到了，驱动谁。**只驱动 Software / Comm 触发的工位**——
    // Continuous 与 Hardware 是相机自己出帧，主机再软触发一次就是平白多跑一轮
    void onPart(quint64 nPartNo, qint64 nAtUs);
    class PartWorker;   // 件号源自己那条线程，定义在 .cpp 里

    link::LinkConfig                                    m_cfg;
    std::unique_ptr<link::PartAggregator>               m_pAggregator;
    std::unique_ptr<link::PlcPartSource>                m_pPartSource;
    std::unique_ptr<foundation::WorkerHost>             m_pPartHost;
    // 20260914 ZJH 主机驱动型工位（触发模式是 Software / Comm 的那些），本机与远程都在里面
    std::vector<link::IStationExecutor*>                m_vecMasterDriven;
    std::atomic<quint64>                                m_nTriggerFailures{0};
    std::unique_ptr<link::SlaveAgent>                   m_pAgent;        // 只有从机侧有
    std::vector<std::unique_ptr<link::IStationExecutor>> m_vecExecutors;
    QHash<QString, link::IStationExecutor*>             m_mapExecutors;  // 工位名 → 执行器
    // 20260914 ZJH 本机那些单独再存一份：onRecord 要把记录喂回给它们，而那是
    // LocalExecutor 才有的入口。另存一张表比 dynamic_cast 便宜，也少一处要想「这是不是本机的」
    QHash<QString, link::LocalExecutor*>               m_mapLocals;
    std::vector<std::unique_ptr<LinkSlot>>              m_vecLinks;
    bool                                                m_bStarted = false;
};

}
