#pragma once
#include "Frame.h"   // 20260903 ZJH Ruling 15：FanoutTarget 直接点名 abi::TriggerSource，不指望靠 RunRecord.h 传递可见
#include "RunRecord.h"
#include "SimCamera.h"
#include "Solution.h"
#include "StationRunner.h"
#include "ToolRegistry.h"
#include <QString>
#include <QStringList>
#include <map>
#include <memory>
#include <vector>

namespace quartz::app {

// 20260903 ZJH 组合根的 v1（10应用 README 的 CompositionRoot 在主从落地时再拆）：把方案装成「相机 → 工位」对象图。
// 每个相机名一台 SimCamera（S2 起按品牌走相机插件），每个 executor==local 的工位一个 StationRunner，
// 相机帧扇出到所有列出它的工位（同一个 FramePtr 进多条队列，帧不可变所以安全）。slave:* 工位记日志跳过（S4）
class SolutionAssembler {
public:
    explicit SolutionAssembler(vision::ToolRegistry& registry);
    ~SolutionAssembler();
    SolutionAssembler(const SolutionAssembler&) = delete;
    SolutionAssembler& operator=(const SolutionAssembler&) = delete;

    bool build(const vision::Solution& solution, const vision::SimCameraConfig& camTemplate, QString* pErr);
    // 20260903 ZJH 终审 I4：§5.6 热更新链的中间一跳。方案侧 setParam 校验修正过之后要有人把值转给对应工位的运行实例，
    // 否则「属性表改值 → 下一轮生效」这条链在装配层断掉，界面只能自己去持 StationRunner*，绕过分层。
    // build() 成功之后调一次。生命周期只有一个方向的要求（定向复审）：本类**不保存** Solution 引用，只把一个
    // 裸捕获 this 的回调装进 solution，所以**装配器必须比 solution 活得久**——声明顺序上装配器排在方案之前
    void bindSolution(vision::Solution& solution);
    bool startAll(QString* pErr);   // 20260903 ZJH 先起工位再起相机取流：帧不会丢进没人消费的队列
    void stopAll();                 // 20260903 ZJH 先停相机（源）再停工位
    // 20260904 ZJH 缺陷 2：界面的「启动/停止」按钮要按当前状态决定按下去做哪件事、按钮上写什么字，得有人能答
    // 「现在跑没跑」。返回的就是 startAll/stopAll 各自维护的那个标志，不另开一套状态。只在控制线程（界面主线程）
    // 读写：startAll/stopAll 本来就要求串行调用（见 ICamera.h 的线程契约），这里不额外加同步
    bool started() const { return m_bStarted; }
    void setPublisher(vision::RecordPublisher fn);
    QStringList stationNames() const;
    vision::StationRunner* runner(const QString& strStation);
    vision::SimCamera* camera(const QString& strCamera);
    static int halconThreadsPerStation(int nStations);   // 20260903 ZJH 物理核数 / 工位数，最小 1（spec §9 预算）

private:
    // 20260903 ZJH Ruling 13：build() 开局清空、失败回滚清空共用一份实现，避免每处失败分支各写一遍三行 clear()；
    // 见 SolutionAssembler.cpp 里 build() 的作用域守卫注释
    void resetContainers();
    // 20260903 ZJH Ruling 15：扇出目标带上这一站自己的触发源标签，build() 时按 def().trigger 算好存进来，
    // startAll() 的逐帧回调里只读不算——RunRecord.source 要如实反映"这帧是怎么触发出来的"（S1 界面要显示），
    // 不能不看工位配的什么触发模式，一律写死 Continuous
    struct FanoutTarget {
        vision::StationRunner* pRunner;
        abi::TriggerSource     source;
    };
    vision::ToolRegistry&                                        m_registry;
    std::map<QString, std::unique_ptr<vision::SimCamera>>        m_mapCameras;
    std::vector<std::unique_ptr<vision::StationRunner>>          m_vecRunners;
    std::map<QString, std::vector<FanoutTarget>>                  m_mapFanout;   // 相机名 → 消费它的工位（各自带触发源标签）
    bool                                                         m_bStarted = false;
};

}
