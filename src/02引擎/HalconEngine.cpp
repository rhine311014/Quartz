#include "HalconEngine.h"
#include "Logger.h"
#include <HVersNum.h>
#include <atomic>

namespace quartz::vision {
namespace {
std::atomic<bool> g_bInitialized{false};
}

bool HalconEngine::init(QString* pErr) {
    if (g_bInitialized.load()) return true;
    try {
        // 20260903 ZJH 最小算子：没授权、运行时 DLL 版本不对、XL 与非 XL 混装都会在这里抛 HException，比跑到工位里才炸强
        HalconCpp::HImage hoProbe;
        hoProbe.GenImageConst("byte", 8, 8);
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QStringLiteral("HALCON self-check failed (%1): %2").arg(e.ErrorCode()).arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
    g_bInitialized.store(true);
    QZ_LOGI("HalconEngine", QStringLiteral("HALCON %1 ready").arg(versionString()));
    return true;
}

bool HalconEngine::isInitialized() { return g_bInitialized.load(); }

QString HalconEngine::versionString() {
    return QStringLiteral("%1.%2").arg(static_cast<int>(HLIB_MAJOR_NUM)).arg(static_cast<int>(HLIB_MINOR_NUM));
}

bool HalconEngine::setThreadNum(int nThreads, QString* pErr) {
    try {
        // 20260903 ZJH tsp_thread_num 是线程专属的设置，thread_num 是全局的；预算按工位线程分配，所以用前者
        HalconCpp::HSystem::SetSystem(HalconCpp::HTuple("tsp_thread_num"), HalconCpp::HTuple(static_cast<Hlong>(nThreads < 1 ? 1 : nThreads)));
        return true;
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        return false;
    }
}

}
