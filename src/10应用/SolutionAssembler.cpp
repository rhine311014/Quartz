#include "SolutionAssembler.h"
#include "FrameBuilder.h"
#include "Logger.h"
#include <QThread>

namespace quartz::app {

using namespace quartz::vision;

SolutionAssembler::SolutionAssembler(ToolRegistry& registry) : m_registry(registry) {}
SolutionAssembler::~SolutionAssembler() { stopAll(); }

int SolutionAssembler::halconThreadsPerStation(int nStations) {
    const int nCores = QThread::idealThreadCount() > 0 ? QThread::idealThreadCount() : 1;
    const int nPer = nStations > 0 ? nCores / nStations : nCores;
    return nPer < 1 ? 1 : nPer;
}

bool SolutionAssembler::build(const Solution& solution, const SimCameraConfig& camTemplate, QString* pErr) {
    if (m_bStarted) { if (pErr) *pErr = QStringLiteral("already started"); return false; }
    m_mapCameras.clear();
    m_vecRunners.clear();
    m_mapFanout.clear();
    int nLocal = 0;
    for (const StationDef& def : solution.stations) if (def.strExecutor == QStringLiteral("local")) ++nLocal;
    const int nThreads = halconThreadsPerStation(nLocal);
    for (const StationDef& def : solution.stations) {
        if (def.strExecutor != QStringLiteral("local")) {
            QZ_LOGW("Assembler", QStringLiteral("station %1 executor %2 not supported yet, skipped").arg(def.strName, def.strExecutor));
            continue;
        }
        if (def.trigger == TriggerMode::Comm) {
            if (pErr) *pErr = QStringLiteral("工位 %1：Comm 触发要 S3 的通信层").arg(def.strName);
            return false;
        }
        auto pRunner = std::make_unique<StationRunner>(def, m_registry, nThreads);
        for (const QString& strCam : def.lstCameras) {
            if (!m_mapCameras.count(strCam)) {
                SimCameraConfig cfg = camTemplate;
                cfg.strName = strCam;
                auto pCam = std::make_unique<SimCamera>(cfg);
                QString strErr;
                if (!pCam->open(strCam, &strErr)) { if (pErr) *pErr = QStringLiteral("相机 %1 打不开：%2").arg(strCam, strErr); return false; }
                m_mapCameras[strCam] = std::move(pCam);
            }
            m_mapFanout[strCam].push_back(pRunner.get());
            if (def.trigger == TriggerMode::Software) {
                // 20260903 ZJH 软触发工位：相机切触发模式，工位的触发函数直接戳相机；一个工位多台相机时戳第一台（v1）
                QString strErr;
                m_mapCameras[strCam]->setFeature(QStringLiteral("TriggerMode"), QStringLiteral("On"), &strErr);
                if (strCam == def.lstCameras.first()) {
                    SimCamera* pCam = m_mapCameras[strCam].get();
                    pRunner->setTriggerFn([pCam] { return pCam->softTrigger(); });
                }
            }
        }
        m_vecRunners.push_back(std::move(pRunner));
    }
    return true;
}

bool SolutionAssembler::startAll(QString* pErr) {
    if (m_bStarted) return true;
    for (auto& pRunner : m_vecRunners) {
        if (!pRunner->start(pErr)) { stopAll(); return false; }
    }
    for (auto& [strCam, pCam] : m_mapCameras) {
        SimCamera* pCamRaw = pCam.get();
        const QString strName = strCam;
        std::vector<StationRunner*> vecTargets = m_mapFanout[strCam];
        if (!pCamRaw->startGrab([pCamRaw, strName, vecTargets](const RawFrame& raw) {
                QString strBuildErr;
                abi::FramePtr p = buildFrame(raw, pCamRaw->pool(), strName, abi::TriggerSource::Continuous, &strBuildErr);
                if (!p) return;
                for (StationRunner* pRunner : vecTargets) pRunner->queue().push(p);   // 20260903 ZJH 同一帧扇出；满了各自丢最旧
            }, pErr)) {
            stopAll();
            return false;
        }
    }
    m_bStarted = true;
    return true;
}

void SolutionAssembler::stopAll() {
    for (auto& [strCam, pCam] : m_mapCameras) pCam->stopGrab();   // 20260903 ZJH 先停源：工位停了以后没人再往队列推
    for (auto& pRunner : m_vecRunners) pRunner->stop();
    m_bStarted = false;
}

void SolutionAssembler::setPublisher(RecordPublisher fn) {
    for (auto& pRunner : m_vecRunners) pRunner->setPublisher(fn);
}

QStringList SolutionAssembler::stationNames() const {
    QStringList lst;
    for (const auto& pRunner : m_vecRunners) lst << pRunner->def().strName;
    return lst;
}

StationRunner* SolutionAssembler::runner(const QString& strStation) {
    for (auto& pRunner : m_vecRunners) if (pRunner->def().strName == strStation) return pRunner.get();
    return nullptr;
}

SimCamera* SolutionAssembler::camera(const QString& strCamera) {
    const auto it = m_mapCameras.find(strCamera);
    return it == m_mapCameras.end() ? nullptr : it->second.get();
}

}
