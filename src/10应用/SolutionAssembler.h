#pragma once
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
    bool startAll(QString* pErr);   // 20260903 ZJH 先起工位再起相机取流：帧不会丢进没人消费的队列
    void stopAll();                 // 20260903 ZJH 先停相机（源）再停工位
    void setPublisher(vision::RecordPublisher fn);
    QStringList stationNames() const;
    vision::StationRunner* runner(const QString& strStation);
    vision::SimCamera* camera(const QString& strCamera);
    static int halconThreadsPerStation(int nStations);   // 20260903 ZJH 物理核数 / 工位数，最小 1（spec §9 预算）

private:
    // 20260903 ZJH Ruling 13：build() 开局清空、失败回滚清空共用一份实现，避免每处失败分支各写一遍三行 clear()；
    // 见 SolutionAssembler.cpp 里 build() 的作用域守卫注释
    void resetContainers();
    vision::ToolRegistry&                                        m_registry;
    std::map<QString, std::unique_ptr<vision::SimCamera>>        m_mapCameras;
    std::vector<std::unique_ptr<vision::StationRunner>>          m_vecRunners;
    std::map<QString, std::vector<vision::StationRunner*>>       m_mapFanout;   // 相机名 → 消费它的工位
    bool                                                         m_bStarted = false;
};

}
