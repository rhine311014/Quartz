#include "HalconEngine.h"
#include "Logger.h"
#include <HVersNum.h>
#include <QByteArray>
#include <atomic>

namespace quartz::vision {
namespace {
std::atomic<bool> g_bInitialized{false};

// 20260913 ZJH 策略 → HALCON 的参数值。写成两个方向的查表而不是 switch 散在各处：
// 读回来的那一路要靠它把 HALCON 的字符串翻回枚举
const char* policyValue(HalconEngine::MemCachePolicy p) {
    switch (p) {
        case HalconEngine::MemCachePolicy::Exclusive: return "exclusive";
        case HalconEngine::MemCachePolicy::Shared:    return "shared";
        case HalconEngine::MemCachePolicy::Idle:      return "idle";
    }
    return "exclusive";
}
}

QString HalconEngine::memCachePolicyName(MemCachePolicy p) { return QString::fromLatin1(policyValue(p)); }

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
    // 20260913 ZJH HC4-T2：临时内存缓存策略在**起任何工位线程之前**设一次——
    // 每线程的缓存是线程起来之后才建的，事后再改只影响将来分配的那部分，已经缓起来的收不回
    // （实测 global_mem_cache=cleanup 还回 0 MB，见头文件里的数）
    QString strPolicyErr;
    if (!setMemCachePolicy(defaultMemCachePolicy(), &strPolicyErr)) {
        // 20260913 ZJH 设不上不算致命：HALCON 照样能跑，只是多吃内存。记一条 Warn 让它可查
        QZ_LOGW("HalconEngine", QStringLiteral("临时内存缓存策略设置失败，沿用 HALCON 缺省：%1").arg(strPolicyErr));
    }
    g_bInitialized.store(true);
    QZ_LOGI("HalconEngine", QStringLiteral("HALCON %1 ready（临时内存缓存 %2）")
                                .arg(versionString(), memCachePolicyName(memCachePolicy())));
    return true;
}

bool HalconEngine::isInitialized() { return g_bInitialized.load(); }

QString HalconEngine::versionString() {
    return QStringLiteral("%1.%2").arg(static_cast<int>(HLIB_MAJOR_NUM)).arg(static_cast<int>(HLIB_MINOR_NUM));
}

bool HalconEngine::setMemCachePolicy(MemCachePolicy policy, QString* pErr) {
    try {
        HalconCpp::HSystem::SetSystem(HalconCpp::HTuple("temporary_mem_cache"), HalconCpp::HTuple(policyValue(policy)));
        // 20260913 ZJH Idle 时把全局缓存也一并关掉：那是另一块「不用也不还」的内存。
        // 其余两档不动 global_mem_cache，保持 HALCON 缺省（exclusive）
        if (policy == MemCachePolicy::Idle)
            HalconCpp::HSystem::SetSystem(HalconCpp::HTuple("global_mem_cache"), HalconCpp::HTuple("idle"));
        return true;
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        return false;
    }
}

HalconEngine::MemCachePolicy HalconEngine::memCachePolicy() {
    try {
        // 20260913 ZJH 从 HALCON 读回来而不是读我们自己存的副本：用例要验证的是「真的设进去了」，
        // 读副本只能验证「我们记得自己设过」，那两件事不一样
        // 20260913 ZJH HALCON C++ 绑定：HSystem::GetSystem 是**返回值**形式（不是出参），
        // 且元素的 .S() 要显式转成 const char*——又两处签名坑，与 CLAUDE.md 记的那批同类
        const HalconCpp::HTuple htValue = HalconCpp::HSystem::GetSystem(HalconCpp::HTuple("temporary_mem_cache"));
        const QString strValue = QString::fromUtf8(static_cast<const char*>(htValue[0].S()));
        if (strValue == QStringLiteral("idle")) return MemCachePolicy::Idle;
        if (strValue == QStringLiteral("shared")) return MemCachePolicy::Shared;
        return MemCachePolicy::Exclusive;   // exclusive / aggregate / 其它都按「缓存开着」看待
    } catch (HalconCpp::HException&) {
        return MemCachePolicy::Exclusive;
    }
}

HalconEngine::MemCachePolicy HalconEngine::defaultMemCachePolicy() {
    // 20260913 ZJH 环境变量优先，便于现场不改代码做 A/B（与 QUARTZ_MEM_BUDGET_MB 同一路数）
    const QByteArray baEnv = qgetenv("QUARTZ_HALCON_MEM_CACHE").trimmed().toLower();
    if (baEnv == "exclusive") return MemCachePolicy::Exclusive;
    if (baEnv == "shared")    return MemCachePolicy::Shared;
    if (baEnv == "idle")      return MemCachePolicy::Idle;
    // 20260913 ZJH 缺省 Idle：本机实测省 2.58 GB 而吞吐区间完全重叠（见头文件里的数与
    // docs/架构基线-HC4.md）。小图高频负载不适用这条结论，用环境变量切回去再实测
    return MemCachePolicy::Idle;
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
