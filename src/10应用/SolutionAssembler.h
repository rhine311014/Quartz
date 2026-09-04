#pragma once
#include "CameraPluginHost.h"   // 20260904 ZJH Task 6：build() 按品牌问宿主要函数表；构造期传入，指针不拥有
#include "Frame.h"   // 20260903 ZJH Ruling 15：FanoutTarget 直接点名 abi::TriggerSource，不指望靠 RunRecord.h 传递可见
#include "ICamera.h"            // 20260904 ZJH Task 6：m_mapCameras/camera() 现在认接口，不再认 SimCamera 具体类型
#include "RunRecord.h"
#include "SimCamera.h"
#include "Solution.h"
#include "StationRunner.h"
#include "ToolRegistry.h"
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>
#include <map>
#include <memory>
#include <vector>

namespace quartz::app {

// 20260903 ZJH 组合根的 v1（10应用 README 的 CompositionRoot 在主从落地时再拆）：把方案装成「相机 → 工位」对象图。
// 20260904 ZJH Task 6：每个相机名一台相机对象——CameraSpec::isSim() 为真时是 SimCamera（S1 语义一字不改），
// 否则按 spec.strBrand 问 CameraPluginHost 要函数表建 PluginCamera（S2）。每个 executor==local 的工位一个
// StationRunner，相机帧扇出到所有列出它的工位（同一个 FramePtr 进多条队列，帧不可变所以安全）。
// slave:* 工位记日志跳过（S4）
class SolutionAssembler {
public:
    // 20260904 ZJH Task 6：pCamHost 缺省空指针——只测 Sim 路径的既有调用方不用为每处构造都现造一个宿主；
    // build() 遇到非 Sim 相机时才会用到它（找不到就报错失败，见 build() 实现）
    explicit SolutionAssembler(vision::ToolRegistry& registry, const vision::CameraPluginHost* pCamHost = nullptr);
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
    vision::ICamera* camera(const QString& strCamera);   // 20260904 ZJH Task 6：返回类型从 SimCamera* 放宽成 ICamera*——要具体类型的调用方自己 dynamic_cast
    static int halconThreadsPerStation(int nStations);   // 20260903 ZJH 物理核数 / 工位数，最小 1（spec §9 预算）
    // 20260904 ZJH Task 6：触发模式 → 有序（特征名,值）序列，纯函数，是 TestTriggerWiring 的被测对象——独立于
    // build()/startAll() 之外单测，不用真造一台相机就能验证四种模式各自的下发内容与先后顺序
    static QVector<QPair<QString, QString>> triggerFeatureSequence(vision::TriggerMode mode, const QString& strTriggerLine);

private:
    // 20260903 ZJH Ruling 13：build() 开局清空、失败回滚清空共用一份实现，避免每处失败分支各写一遍三行 clear()；
    // 见 SolutionAssembler.cpp 里 build() 的作用域守卫注释
    void resetContainers();
    // 20260903 ZJH Ruling 15：扇出目标带上这一站自己的触发源标签，build() 时按 def().trigger 算好存进来，
    // startAll() 的逐帧回调里只读不算——RunRecord.source 要如实反映"这帧是怎么触发出来的"（S1 界面要显示），
    // 不能不看工位配的什么触发模式，一律写死 Continuous
    // 20260904 ZJH Task 6：多存一份 strTriggerLine（这台相机的硬触发线，CameraSpec::strTriggerLine）——它是相机级
    // 属性，跟着扇出条目走最省事，startAll() 组 triggerFeatureSequence 时直接从这里取，不用另开一张
    // 「相机名 → 触发线」的表；同一台相机的多个扇出条目里这个值必然相同（都来自同一次 CameraSpec::fromJson）
    struct FanoutTarget {
        vision::StationRunner* pRunner;
        abi::TriggerSource     source;
        QString                strTriggerLine;
    };
    vision::ToolRegistry&                                        m_registry;
    const vision::CameraPluginHost*                               m_pCamHost;   // 20260904 ZJH Task 6：不拥有，可空；build() 遇到非 Sim 相机时问它要函数表
    std::map<QString, std::unique_ptr<vision::ICamera>>          m_mapCameras;
    std::vector<std::unique_ptr<vision::StationRunner>>          m_vecRunners;
    std::map<QString, std::vector<FanoutTarget>>                  m_mapFanout;   // 相机名 → 消费它的工位（各自带触发源标签与触发线）
    bool                                                         m_bStarted = false;
};

}
