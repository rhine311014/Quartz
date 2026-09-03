#include "SolutionAssembler.h"
#include "FrameBuilder.h"
#include "Logger.h"
#include <QThread>

namespace quartz::app {

using namespace quartz::vision;

namespace {
// 20260903 ZJH Ruling 13：build() 里除了「已在跑」那条早退，往下任何一条 return false 都必须让三个容器回到清空
// 状态再走——某工位有多台相机、前面几台 open() 成功、后面一台失败时，这一站的局部 pRunner（还没 push 进
// m_vecRunners）在失败分支返回时被析构，但它的裸指针可能已经塞进了前面成功那台相机的 m_mapFanout 条目，
// 不清空就是悬空指针。用一个通用的作用域退出守卫代替在每条 return false 前手写三行 clear()：构造时记下要做的
// 收尾动作，析构时如果没被 dismiss() 就执行；唯一的成功路径（return true 之前）显式 dismiss()，其余分支
// （含以后新增的失败分支）离开作用域时自动收尾，不用每处都记得改。模板而非 std::function：闭包类型在编译期
// 确定，没有类型擦除开销，也不需要额外 #include <functional>
template <typename Fn>
class ScopeGuard {
public:
    explicit ScopeGuard(Fn fn) : m_fn(std::move(fn)) {}
    ~ScopeGuard() { if (m_bArmed) m_fn(); }
    ScopeGuard(const ScopeGuard&) = delete;
    ScopeGuard& operator=(const ScopeGuard&) = delete;
    void dismiss() { m_bArmed = false; }
private:
    Fn   m_fn;
    bool m_bArmed = true;
};
template <typename Fn> ScopeGuard<Fn> makeScopeGuard(Fn fn) { return ScopeGuard<Fn>(std::move(fn)); }
}

SolutionAssembler::SolutionAssembler(ToolRegistry& registry) : m_registry(registry) {}
SolutionAssembler::~SolutionAssembler() { stopAll(); }

int SolutionAssembler::halconThreadsPerStation(int nStations) {
    const int nCores = QThread::idealThreadCount() > 0 ? QThread::idealThreadCount() : 1;
    const int nPer = nStations > 0 ? nCores / nStations : nCores;
    return nPer < 1 ? 1 : nPer;
}

void SolutionAssembler::resetContainers() {
    // 20260903 ZJH build() 开局清空与失败回滚共用这一份：三个容器永远同生共死，不能只清一部分
    m_mapCameras.clear();
    m_vecRunners.clear();
    m_mapFanout.clear();
}

bool SolutionAssembler::build(const Solution& solution, const SimCameraConfig& camTemplate, QString* pErr) {
    if (m_bStarted) { if (pErr) *pErr = QStringLiteral("already started"); return false; }
    resetContainers();
    // 20260903 ZJH Ruling 13：从这里开始任何一条失败 return 都要让三个容器回到空状态，见上面 ScopeGuard 的注释；
    // 只有函数末尾成功路径会 dismiss()
    auto guard = makeScopeGuard([this] { resetContainers(); });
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
    guard.dismiss();   // 20260903 ZJH 走到这里说明全部工位都装配成功，容器保留，不回滚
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
