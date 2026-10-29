#include "HalconEngine.h"
#include "Logger.h"
#include "Paths.h"       // 20260929 ZJH FFT 优化数据落在 <root>/config
#include <HVersNum.h>
#include <QByteArray>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QStringList>   // 20260929 ZJH licenseText / 模块表拼接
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
    // 20260929 ZJH 讲义精读 P3：启动时把「实际加载的库 + 授权」落一行日志，快到期再落一条 WARN。
    // 混装 XL / 非 XL、PATH 上抓到旧库、授权临期，都是停线之前唯一能提前看见的地方
    const HalconRuntimeInfo info = runtimeInfo();
    QZ_LOGI("HalconEngine", runtimeSummary(info));
    if (!info.bLicenseValid) {
        QZ_LOGW("HalconEngine", QStringLiteral("HALCON 授权无效（current_license_info = invalid）：算子会报 20xx 授权错"));
    } else if (info.strExpiry != QLatin1String("permanent") && info.nDaysToExpiry >= 0 && info.nDaysToExpiry <= kLicenseWarnDays) {
        QZ_LOGW("HalconEngine", QStringLiteral("HALCON 授权 %1 天后到期（%2）：到期后所有算子报 #2042「Feature has expired」，产线会整条停——提前续期")
                                    .arg(info.nDaysToExpiry).arg(info.strExpiry));
    }
    // 20260929 ZJH 讲义精读 P4：本机生成过 FFT 优化数据就读进来（实测 2 ms）；读不进不致命，只是按未优化跑
    const QString strFft = fftOptimizationPath();
    if (QFileInfo::exists(strFft)) {
        QElapsedTimer timer;
        timer.start();
        QString strFftErr;  // 读失败的原因
        if (loadFftOptimization(strFft, &strFftErr)) {
            QZ_LOGI("HalconEngine", QStringLiteral("已载入 FFT 优化数据 %1（%2 ms）").arg(strFft).arg(timer.elapsed()));
        } else {
            QZ_LOGW("HalconEngine", QStringLiteral("FFT 优化数据读不进，按未优化跑（换过机器或 HALCON 版本就删掉它重新生成）：%1").arg(strFftErr));
        }
    }
    return true;
}

QString HalconEngine::fftOptimizationPath() {
    return foundation::Paths::config() + QStringLiteral("/halcon_fft_optimization.dat");  // 按运行根目录走，不写死
}

bool HalconEngine::loadFftOptimization(const QString& strPath, QString* pErr) {
    try {
        HalconCpp::ReadFftOptimizationData(HalconCpp::HTuple(QDir::toNativeSeparators(strPath).toUtf8().constData()));
        return true;  // 读进来了
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        return false;
    }
}

bool HalconEngine::optimizeRftAndSave(const QVector<QSize>& vecSizes, const QString& strPath, QString* pErr) {
    if (vecSizes.isEmpty()) { if (pErr) *pErr = QStringLiteral("没给图幅"); return false; }
    const QString strTmp = strPath + QStringLiteral(".tmp");  // 先写临时文件，成功再换名
    try {
        // 20260929 ZJH 逐个图幅优化：文档——一个图幅的优化不影响别的图幅，要几个就调几次，数据在进程里累加
        for (const QSize& sz : vecSizes) {
            HalconCpp::OptimizeRftSpeed(HalconCpp::HTuple(static_cast<Hlong>(sz.width())), HalconCpp::HTuple(static_cast<Hlong>(sz.height())),
                                        HalconCpp::HTuple("standard"));
        }
        QDir().mkpath(QFileInfo(strPath).absolutePath());  // config 目录可能还没建
        QFile::remove(strTmp);
        HalconCpp::WriteFftOptimizationData(HalconCpp::HTuple(QDir::toNativeSeparators(strTmp).toUtf8().constData()));
    } catch (HalconCpp::HException& e) {
        QFile::remove(strTmp);
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        return false;
    }
    // 20260929 ZJH 换名：旧文件先删（Windows 上 rename 不覆盖）；换不成就把临时文件也清掉
    QFile::remove(strPath);
    if (!QFile::rename(strTmp, strPath)) {
        QFile::remove(strTmp);
        if (pErr) *pErr = QStringLiteral("写好的优化数据换名失败：%1").arg(strPath);
        return false;
    }
    return true;  // 生成并落盘
}

bool HalconEngine::parseFftSizes(const QString& strSpec, QVector<QSize>* pOut, QString* pErr) {
    QVector<QSize> vec;  // 解析结果
    // 20260929 ZJH 逗号分隔、每项「宽x高」（x 不分大小写）
    for (const QString& strItem : strSpec.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QStringList lst = strItem.trimmed().split(QLatin1Char('x'), Qt::KeepEmptyParts, Qt::CaseInsensitive);
        bool bW = false, bH = false;  // 宽高各自转成整数成没成
        const int nW = lst.size() == 2 ? lst[0].trimmed().toInt(&bW) : 0;
        const int nH = lst.size() == 2 ? lst[1].trimmed().toInt(&bH) : 0;
        if (!bW || !bH || nW < 8 || nH < 8) {
            if (pErr) *pErr = QStringLiteral("图幅「%1」不对：要写成 宽x高（如 5472x3648），宽高都 ≥ 8").arg(strItem.trimmed());
            return false;
        }
        vec.push_back(QSize(nW, nH));
    }
    if (vec.isEmpty()) { if (pErr) *pErr = QStringLiteral("没给图幅（如 --optimize-fft=5472x3648,2048x2048）"); return false; }
    if (pOut) *pOut = vec;
    return true;  // 解析成功
}

namespace {
// 20260929 ZJH 元组元素按类型转字符串。HALCON 出参元组的元素各自带类型（同一个键在不同版本可能给数也可能给串），
// 所以按 Type() 分派，不假设是字符串。HTupleElement 没有 ToString，数值自己格式化
QString elemToString(const HalconCpp::HTupleElement& e) {
    switch (e.Type()) {
        case HalconCpp::eElementTypeString: return QString::fromUtf8(e.S().Text());
        case HalconCpp::eElementTypeLong:   return QString::number(static_cast<qlonglong>(e.L()));
        case HalconCpp::eElementTypeDouble: return QString::number(e.D(), 'g', 12);
        default:                            return QString();  // 句柄等：这里用不到
    }
}

// 20260929 ZJH get_system 取一项转字符串；取不到（旧版本没有这个键、授权异常）返回空串，不抛
QString systemString(const char* szKey) {
    try {
        const HalconCpp::HTuple ht = HalconCpp::HSystem::GetSystem(HalconCpp::HTuple(szKey));
        return ht.Length() > 0 ? elemToString(ht[0]) : QString();  // 取第一元；没有值按空
    } catch (HalconCpp::HException&) {
        return QString();  // 取不到按空
    }
}
}   // namespace

int HalconEngine::daysToExpiry(const QString& strExpiry, const QDate& today) {
    const QString s = strExpiry.trimmed();
    if (s.isEmpty() || s.compare(QLatin1String("permanent"), Qt::CaseInsensitive) == 0) return -1;  // 永久或没有
    // 20260929 ZJH ISO 8601：可能只有日期，也可能带时间——取前 10 位按日期解析，两种写法都吃
    const QDate d = QDate::fromString(s.left(10), Qt::ISODate);
    if (!d.isValid() || !today.isValid()) return -1;  // 解析不了
    return static_cast<int>(today.daysTo(d));  // 到期日在今天之后为正、已过期为负
}

HalconRuntimeInfo HalconEngine::runtimeInfo() {
    HalconRuntimeInfo info;
    info.strVersion = systemString("version");
    info.strFileVersion = systemString("file_version");
    info.strLibrary = systemString("library_fullname");
    info.bXl = (systemString("halcon_xl") == QLatin1String("true"));
    info.strEdition = systemString("licensed_product_edition");
    try {
        // 20260929 ZJH current_license_info：授权无效时只有一个元素 'invalid'；否则按文档顺序
        // [0] 授权文件 [1] 类型 [2] 最高版本 [3] 到期日 [4] 模块 [5] 并发数 [6] 会话数 [7] 主机号 [8] 标志 [9] 附注
        const HalconCpp::HTuple ht = HalconCpp::HSystem::GetSystem(HalconCpp::HTuple("current_license_info"));
        auto at = [&ht](Hlong i) {
            // 20260929 ZJH 越界按空串（文档：某项取不到时本来就返回空串）
            return i < ht.Length() ? elemToString(ht[i]) : QString();
        };
        info.bLicenseValid = !(ht.Length() == 1 && at(0) == QLatin1String("invalid")) && ht.Length() > 1;
        if (info.bLicenseValid) {
            info.strLicenseType = at(1);
            info.strLicensedVersion = at(2);
            info.strExpiry = at(3);
            info.strModules = at(4);
            info.strHostId = at(7);
            info.nDaysToExpiry = daysToExpiry(info.strExpiry, QDate::currentDate());
        }
        // 20260929 ZJH 本机开发授权实测：current_license_info 的「最高版本」「模块」两格是空的（模块那格 hrun 里读出来
        // 甚至是乱码），文档也说取不到时给空串。空了就改用专门的键再问一次；仍然没有就留空，由摘要写「未取到」
        if (info.bLicenseValid && info.strLicensedVersion.isEmpty()) info.strLicensedVersion = systemString("licensed_version");
        if (info.bLicenseValid && info.strModules.isEmpty()) {
            try {
                const HalconCpp::HTuple htMods = HalconCpp::HSystem::GetSystem(HalconCpp::HTuple("licensed_modules"));
                QStringList lstMods;  // 逐个模块名
                // 20260929 ZJH 这个键给的是**逐个元素**的模块表，拼成与 current_license_info 同一种写法
                for (Hlong i = 0; i < htMods.Length(); ++i) lstMods << elemToString(htMods[i]);
                info.strModules = lstMods.join(QStringLiteral(" | "));
            } catch (HalconCpp::HException&) {
                // 20260929 ZJH 取不到就留空
            }
        }
    } catch (HalconCpp::HException&) {
        info.bLicenseValid = false;  // 连查都查不了：按无效报
    }
    return info;
}

QString HalconEngine::licenseText(const HalconRuntimeInfo& info) {
    if (!info.bLicenseValid) return QStringLiteral("授权无效");  // 20260929 ZJH 查不到或 invalid
    // 20260929 ZJH 到期那一段：永久 / 剩几天 / 已过期（或解析不了）三种说法
    QString strExpiry;
    if (info.strExpiry.compare(QLatin1String("permanent"), Qt::CaseInsensitive) == 0) {
        strExpiry = QStringLiteral("永久授权");
    } else if (info.nDaysToExpiry >= 0) {
        strExpiry = QStringLiteral("%1 到期（还剩 %2 天）").arg(info.strExpiry).arg(info.nDaysToExpiry);
    } else {
        strExpiry = QStringLiteral("到期日 %1").arg(info.strExpiry.isEmpty() ? QStringLiteral("未知") : info.strExpiry);
    }
    // 20260929 ZJH 取不到的格子不写（本机开发授权的「最高版本」就是空的，写出来成了「最高  ·」）
    QStringList lstParts;
    if (!info.strLicenseType.isEmpty()) lstParts << info.strLicenseType;
    if (!info.strLicensedVersion.isEmpty()) lstParts << QStringLiteral("最高 %1").arg(info.strLicensedVersion);
    lstParts << strExpiry;
    return lstParts.join(QStringLiteral(" · "));  // 交回授权那一段
}

QString HalconEngine::runtimeSummary(const HalconRuntimeInfo& info) {
    return QStringLiteral("HALCON %1（文件版本 %2，%3%4）库 %5；授权 %6；模块 %7")
        .arg(info.strVersion, info.strFileVersion, info.bXl ? QStringLiteral("XL 版") : QStringLiteral("标准版"),
             info.strEdition.isEmpty() ? QString() : QStringLiteral("，%1").arg(info.strEdition),
             info.strLibrary.isEmpty() ? QStringLiteral("（未取到）") : info.strLibrary,
             licenseText(info),
             info.strModules.isEmpty() ? QStringLiteral("（未取到）") : info.strModules);  // 交回一行摘要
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
    const Hlong nWant = static_cast<Hlong>(nThreads < 1 ? 1 : nThreads);   // 20261029 ZJH 要设的值（不足 1 按 1）
    try {
        // 20260903 ZJH tsp_thread_num 是线程专属的设置，thread_num 是全局的；预算按工位线程分配，所以用前者
        HalconCpp::HSystem::SetSystem(HalconCpp::HTuple("tsp_thread_num"), HalconCpp::HTuple(nWant));
        // 20261029 ZJH 审核 A2-18 / A6-3：设完读回核对——各线程的专属预算之和超过逻辑处理器数时，后设的线程 SetSystem 不抛、读回 -1（Q12b 10-15 实测），
        // 20261029 ZJH 这条线程其实按全局 thread_num 跑、与别的线程抢核。原来照样返回真，调用方的 WARN 永远报不出来
        const Hlong nGot = HalconCpp::HSystem::GetSystem("tsp_thread_num")[0].L();   // 20261029 ZJH 本线程此刻生效的值
        if (nGot != nWant) {   // 20261029 ZJH 没设上（或被 HALCON 改成别的）：交回假并带读回值
            if (pErr) {
                *pErr = QStringLiteral("tsp_thread_num 设 %1、读回 %2（读回 -1 = 各线程的 HALCON 专属线程预算之和超过了逻辑处理器数、这条线程没设上，按全局 thread_num 跑）")
                            .arg(static_cast<qlonglong>(nWant)).arg(static_cast<qlonglong>(nGot));
            }
            return false;   // 20261029 ZJH 没设成
        }
        return true;   // 20261029 ZJH 设上了
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        return false;
    }
}

}
