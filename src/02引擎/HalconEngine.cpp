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
std::atomic<bool> g_bInitialized{false};  // 20261031 ZJH init 成功后置真（幂等判断与查询都读它）

// 20260913 ZJH 策略 → HALCON 的参数值。写成两个方向的查表而不是 switch 散在各处：
// 读回来的那一路要靠它把 HALCON 的字符串翻回枚举
const char* policyValue(HalconEngine::MemCachePolicy p) {
    // 20261031 ZJH 三档策略各对应一个 HALCON 参数值
    switch (p) {
        case HalconEngine::MemCachePolicy::Exclusive: return "exclusive";  // 20261031 ZJH 每线程各缓存一份（HALCON 缺省）
        case HalconEngine::MemCachePolicy::Shared:    return "shared";     // 20261031 ZJH 所有线程共用一个缓存池
        case HalconEngine::MemCachePolicy::Idle:      return "idle";       // 20261031 ZJH 关掉临时内存缓存
    }
    return "exclusive";  // 20261031 ZJH 枚举之外的值（不应出现）按 HALCON 缺省档
}
}

// 20261031 ZJH 策略档位的名字，直接用 HALCON 参数值（进日志与报文用）
QString HalconEngine::memCachePolicyName(MemCachePolicy p) { return QString::fromLatin1(policyValue(p)); }

// 20261031 ZJH 进程内一次初始化：自检 HALCON、设内存缓存策略、把实际加载的库与授权写进日志、读 FFT 优化数据。自检失败返回假，原因写进 pErr
bool HalconEngine::init(QString* pErr) {
    if (g_bInitialized.load()) return true;  // 20261031 ZJH 已初始化过：幂等，直接报成功
    try {  // 20261031 ZJH 自检算子抛的 HException 在下面接住
        // 20260903 ZJH 最小算子：没授权、运行时 DLL 版本不对、XL 与非 XL 混装都会在这里抛 HException，比跑到工位里才炸强
        HalconCpp::HImage hoProbe;
        hoProbe.GenImageConst("byte", 8, 8);  // 20261031 ZJH 生成 8×8 的 byte 常量图：算子能跑通即自检通过
    } catch (HalconCpp::HException& e) {      // 20261031 ZJH 自检算子抛错：授权、运行时或混装有问题
        // 20261031 ZJH 调用方要原因时，写入 HALCON 错误码与错误文本
        if (pErr) *pErr = QStringLiteral("HALCON self-check failed (%1): %2").arg(e.ErrorCode()).arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;  // 20261031 ZJH 自检没过，初始化标志保持未置
    }
    // 20260913 ZJH HC4-T2：临时内存缓存策略在**起任何工位线程之前**设一次——
    // 每线程的缓存是线程起来之后才建的，事后再改只影响将来分配的那部分，已经缓起来的收不回
    // （实测 global_mem_cache=cleanup 还回 0 MB，见头文件里的数）
    QString strPolicyErr;
    // 20261031 ZJH 应用缺省缓存策略（环境变量可覆盖），失败原因取回到「strPolicyErr」
    if (!setMemCachePolicy(defaultMemCachePolicy(), &strPolicyErr)) {
        // 20260913 ZJH 设不上不算致命：HALCON 照样能跑，只是多吃内存。记一条 Warn 让它可查
        QZ_LOGW("HalconEngine", QStringLiteral("临时内存缓存策略设置失败，沿用 HALCON 缺省：%1").arg(strPolicyErr));
    }
    g_bInitialized.store(true);  // 20261031 ZJH 自检已过：置标志，之后再调 init 直接返回真
    // 20261031 ZJH 记就绪日志：编译期版本号，加从 HALCON 读回的实际缓存策略
    QZ_LOGI("HalconEngine", QStringLiteral("HALCON %1 ready（临时内存缓存 %2）")
                                .arg(versionString(), memCachePolicyName(memCachePolicy())));
    // 20260929 ZJH 讲义精读 P3：启动时把「实际加载的库 + 授权」落一行日志，快到期再落一条 WARN。
    // 混装 XL / 非 XL、PATH 上抓到旧库、授权临期，都是停线之前唯一能提前看见的地方
    const HalconRuntimeInfo info = runtimeInfo();
    QZ_LOGI("HalconEngine", runtimeSummary(info));  // 20261031 ZJH 一行写全版本、实际加载的库、授权与模块
    // 20261031 ZJH 授权无效（查不到，或只给了 invalid）
    if (!info.bLicenseValid) {
        // 20261031 ZJH 落一条告警：之后算子会报授权错
        QZ_LOGW("HalconEngine", QStringLiteral("HALCON 授权无效（current_license_info = invalid）：算子会报 20xx 授权错"));
    } else if (info.strExpiry != QLatin1String("permanent") && info.nDaysToExpiry >= 0 && info.nDaysToExpiry <= kLicenseWarnDays) {  // 20261031 ZJH 有期限、未过期且剩余天数不超过告警线（30 天）
        // 20261031 ZJH 告警写明剩几天与到期日，提醒提前续期
        QZ_LOGW("HalconEngine", QStringLiteral("HALCON 授权 %1 天后到期（%2）：到期后所有算子报 #2042「Feature has expired」，产线会整条停——提前续期")
                                    .arg(info.nDaysToExpiry).arg(info.strExpiry));
    }
    // 20260929 ZJH 讲义精读 P4：本机生成过 FFT 优化数据就读进来（实测 2 ms）；读不进不致命，只是按未优化跑
    const QString strFft = fftOptimizationPath();
    // 20261031 ZJH 本机生成过优化数据才读，文件不存在就跳过
    if (QFileInfo::exists(strFft)) {
        QElapsedTimer timer;  // 20261031 ZJH 量读优化数据的耗时（成功时写进日志）
        timer.start();      // 20261031 ZJH 读之前起表
        QString strFftErr;  // 读失败的原因
        // 20261031 ZJH 读优化数据：成功记带耗时的 Info，失败只告警
        if (loadFftOptimization(strFft, &strFftErr)) {
            // 20261031 ZJH 记文件路径与读取耗时（毫秒）
            QZ_LOGI("HalconEngine", QStringLiteral("已载入 FFT 优化数据 %1（%2 ms）").arg(strFft).arg(timer.elapsed()));
        } else {            // 20261031 ZJH 读不进：只告警，不算初始化失败
            // 20261031 ZJH 告警带上 HALCON 给的原因，并提示删掉重新生成
            QZ_LOGW("HalconEngine", QStringLiteral("FFT 优化数据读不进，按未优化跑（换过机器或 HALCON 版本就删掉它重新生成）：%1").arg(strFftErr));
        }
    }
    return true;  // 20261031 ZJH 初始化成功（缓存策略与 FFT 数据失败都不影响）
}

// 20261031 ZJH FFT 优化数据文件的位置：运行根目录的 config 子目录下
QString HalconEngine::fftOptimizationPath() {
    return foundation::Paths::config() + QStringLiteral("/halcon_fft_optimization.dat");  // 按运行根目录走，不写死
}

// 20261031 ZJH 读入一份 FFT 优化数据。成功返回真，失败返回假并在 pErr 里给 HALCON 的错误文本
bool HalconEngine::loadFftOptimization(const QString& strPath, QString* pErr) {
    try {             // 20261031 ZJH 读文件出错时 HALCON 抛异常，下面接住
        // 20261031 ZJH 路径转本地分隔符、按 UTF-8 交给 HALCON 读入
        HalconCpp::ReadFftOptimizationData(HalconCpp::HTuple(QDir::toNativeSeparators(strPath).toUtf8().constData()));
        return true;  // 读进来了
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH HALCON 读文件报错
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());  // 20261031 ZJH 调用方要原因就交回 HALCON 的错误文本
        return false;  // 20261031 ZJH 读失败：调用方按未优化跑
    }
}

// 20261031 ZJH 按给定图幅逐个优化实数 FFT，再整体写成文件（先写临时文件再换名）。成功返回真，失败返回假并在 pErr 里给原因
bool HalconEngine::optimizeRftAndSave(const QVector<QSize>& vecSizes, const QString& strPath, QString* pErr) {
    if (vecSizes.isEmpty()) { if (pErr) *pErr = QStringLiteral("没给图幅"); return false; }  // 20261031 ZJH 没给图幅：直接报错，不生成文件
    const QString strTmp = strPath + QStringLiteral(".tmp");  // 先写临时文件，成功再换名
    try {  // 20261031 ZJH 优化和写文件的 HALCON 异常在下面统一接住
        // 20260929 ZJH 逐个图幅优化：文档——一个图幅的优化不影响别的图幅，要几个就调几次，数据在进程里累加
        for (const QSize& sz : vecSizes) {
            // 20261031 ZJH 按这个图幅的宽高做实数 FFT 速度优化（standard 档，较慢，大图一次可达数秒）
            HalconCpp::OptimizeRftSpeed(HalconCpp::HTuple(static_cast<Hlong>(sz.width())), HalconCpp::HTuple(static_cast<Hlong>(sz.height())),
                                        HalconCpp::HTuple("standard"));
        }
        QDir().mkpath(QFileInfo(strPath).absolutePath());  // config 目录可能还没建
        QFile::remove(strTmp);  // 20261031 ZJH 先删掉上次可能残留的临时文件
        // 20261031 ZJH 把进程里当前的全部 FFT 优化数据写进临时文件
        HalconCpp::WriteFftOptimizationData(HalconCpp::HTuple(QDir::toNativeSeparators(strTmp).toUtf8().constData()));
    } catch (HalconCpp::HException& e) {                   // 20261031 ZJH 优化或写文件失败
        QFile::remove(strTmp);  // 20261031 ZJH 删掉临时文件：可能是写了一半的，也可能是上次残留的
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());  // 20261031 ZJH 交回 HALCON 的错误文本
        return false;           // 20261031 ZJH 生成失败，正式文件没动过
    }
    // 20260929 ZJH 换名：旧文件先删（Windows 上 rename 不覆盖）；换不成就把临时文件也清掉
    QFile::remove(strPath);
    // 20261031 ZJH 把临时文件改成正式文件名
    if (!QFile::rename(strTmp, strPath)) {
        QFile::remove(strTmp);  // 20261031 ZJH 换名失败：临时文件也删掉
        if (pErr) *pErr = QStringLiteral("写好的优化数据换名失败：%1").arg(strPath);  // 20261031 ZJH 错误文本带上目标路径
        return false;           // 20261031 ZJH 换名失败，按生成失败报
    }
    return true;  // 生成并落盘
}

// 20261031 ZJH 解析「宽x高,宽x高」图幅清单：全部合法才返回真并写进 pOut，任一项不对返回假并在 pErr 里点名
bool HalconEngine::parseFftSizes(const QString& strSpec, QVector<QSize>* pOut, QString* pErr) {
    QVector<QSize> vec;  // 解析结果
    // 20260929 ZJH 逗号分隔、每项「宽x高」（x 不分大小写）
    for (const QString& strItem : strSpec.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        // 20261031 ZJH 去首尾空白后按 x（不分大小写）拆段，保留空段，段数不是 2 就判格式错
        const QStringList lst = strItem.trimmed().split(QLatin1Char('x'), Qt::KeepEmptyParts, Qt::CaseInsensitive);
        bool bW = false, bH = false;  // 宽高各自转成整数成没成
        const int nW = lst.size() == 2 ? lst[0].trimmed().toInt(&bW) : 0;  // 20261031 ZJH 恰好两段才转宽，否则宽按 0 且 bW 为假
        const int nH = lst.size() == 2 ? lst[1].trimmed().toInt(&bH) : 0;  // 20261031 ZJH 恰好两段才转高，否则高按 0 且 bH 为假
        // 20261031 ZJH 宽或高不是整数、或小于 8：这一项不合法
        if (!bW || !bH || nW < 8 || nH < 8) {
            // 20261031 ZJH 错误文本点名这一项，并给出正确写法
            if (pErr) *pErr = QStringLiteral("图幅「%1」不对：要写成 宽x高（如 5472x3648），宽高都 ≥ 8").arg(strItem.trimmed());
            return false;  // 20261031 ZJH 一项不对整份作废，pOut 不动
        }
        vec.push_back(QSize(nW, nH));  // 20261031 ZJH 这一项合法，收进结果
    }
    // 20261031 ZJH 一项都没有（空串或只有逗号）也算错
    if (vec.isEmpty()) { if (pErr) *pErr = QStringLiteral("没给图幅（如 --optimize-fft=5472x3648,2048x2048）"); return false; }
    if (pOut) *pOut = vec;             // 20261031 ZJH 调用方要结果才写回（只校验时传空指针）
    return true;  // 解析成功
}

namespace {
// 20260929 ZJH 元组元素按类型转字符串。HALCON 出参元组的元素各自带类型（同一个键在不同版本可能给数也可能给串），
// 所以按 Type() 分派，不假设是字符串。HTupleElement 没有 ToString，数值自己格式化
QString elemToString(const HalconCpp::HTupleElement& e) {
    // 20261031 ZJH 按元素自身的类型分派
    switch (e.Type()) {
        case HalconCpp::eElementTypeString: return QString::fromUtf8(e.S().Text());  // 20261031 ZJH 字符串元素按 UTF-8 转
        case HalconCpp::eElementTypeLong:   return QString::number(static_cast<qlonglong>(e.L()));  // 20261031 ZJH 整数元素转十进制文本
        case HalconCpp::eElementTypeDouble: return QString::number(e.D(), 'g', 12);                 // 20261031 ZJH 浮点元素按 12 位有效数字转
        default:                            return QString();  // 句柄等：这里用不到
    }
}

// 20260929 ZJH get_system 取一项转字符串；取不到（旧版本没有这个键、授权异常）返回空串，不抛
QString systemString(const char* szKey) {
    try {  // 20261031 ZJH 键不存在或授权异常时 HALCON 会抛，下面接住
        // 20261031 ZJH 按键名查一项 HALCON 系统参数
        const HalconCpp::HTuple ht = HalconCpp::HSystem::GetSystem(HalconCpp::HTuple(szKey));
        return ht.Length() > 0 ? elemToString(ht[0]) : QString();  // 取第一元；没有值按空
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 取不到：旧版本没有这个键或授权异常
        return QString();  // 取不到按空
    }
}
}   // namespace

// 20261031 ZJH 到期日距 today 还有几天（已过期为负），永久、空串或解析不了返回 -1
int HalconEngine::daysToExpiry(const QString& strExpiry, const QDate& today) {
    const QString s = strExpiry.trimmed();  // 20261031 ZJH 去掉首尾空白再判
    if (s.isEmpty() || s.compare(QLatin1String("permanent"), Qt::CaseInsensitive) == 0) return -1;  // 永久或没有
    // 20260929 ZJH ISO 8601：可能只有日期，也可能带时间——取前 10 位按日期解析，两种写法都吃
    const QDate d = QDate::fromString(s.left(10), Qt::ISODate);
    if (!d.isValid() || !today.isValid()) return -1;  // 解析不了
    return static_cast<int>(today.daysTo(d));  // 到期日在今天之后为正、已过期为负
}

// 20261031 ZJH 运行时读 HALCON 的版本、库与授权信息：每项各自容错，取不到的留缺省（关于框与启动日志共用）
HalconRuntimeInfo HalconEngine::runtimeInfo() {
    HalconRuntimeInfo info;  // 20261031 ZJH 逐项填写，缺省是空串、授权无效、天数 -1
    info.strVersion = systemString("version");  // 20261031 ZJH 版本号，如 26.05
    info.strFileVersion = systemString("file_version");  // 20261031 ZJH 文件版本：版本加修订与构建号
    info.strLibrary = systemString("library_fullname");  // 20261031 ZJH 实际加载的 HALCON 库全路径
    info.bXl = (systemString("halcon_xl") == QLatin1String("true"));  // 20261031 ZJH 是否 XL 版（允许 32768 以上的图）
    info.strEdition = systemString("licensed_product_edition");       // 20261031 ZJH 授权的产品版别（Progress / Steady 等）
    try {  // 20261031 ZJH 授权信息整体查不了时，下面按授权无效处理
        // 20260929 ZJH current_license_info：授权无效时只有一个元素 'invalid'；否则按文档顺序
        // [0] 授权文件 [1] 类型 [2] 最高版本 [3] 到期日 [4] 模块 [5] 并发数 [6] 会话数 [7] 主机号 [8] 标志 [9] 附注
        const HalconCpp::HTuple ht = HalconCpp::HSystem::GetSystem(HalconCpp::HTuple("current_license_info"));
        // 20261031 ZJH 小工具：按下标取授权元组的一项，转成字符串
        auto at = [&ht](Hlong i) {
            // 20260929 ZJH 越界按空串（文档：某项取不到时本来就返回空串）
            return i < ht.Length() ? elemToString(ht[i]) : QString();
        };
        // 20261031 ZJH 不是单个 invalid、且不止一个元素，才算授权有效
        info.bLicenseValid = !(ht.Length() == 1 && at(0) == QLatin1String("invalid")) && ht.Length() > 1;
        // 20261031 ZJH 授权有效才按文档下标逐格取
        if (info.bLicenseValid) {
            info.strLicenseType = at(1);  // 20261031 ZJH 授权类型：runtime / development 等
            info.strLicensedVersion = at(2);  // 20261031 ZJH 授权允许的最高 HALCON 版本
            info.strExpiry = at(3);           // 20261031 ZJH 到期日（ISO 8601）或 permanent
            info.strModules = at(4);          // 20261031 ZJH 授权模块，以竖线分隔
            info.strHostId = at(7);           // 20261031 ZJH 取得授权所用的主机号
            info.nDaysToExpiry = daysToExpiry(info.strExpiry, QDate::currentDate());  // 20261031 ZJH 按今天算离到期还剩几天
        }
        // 20260929 ZJH 本机开发授权实测：current_license_info 的「最高版本」「模块」两格是空的（模块那格 hrun 里读出来
        // 甚至是乱码），文档也说取不到时给空串。空了就改用专门的键再问一次；仍然没有就留空，由摘要写「未取到」
        if (info.bLicenseValid && info.strLicensedVersion.isEmpty()) info.strLicensedVersion = systemString("licensed_version");
        // 20261031 ZJH 模块那格是空的：改用 licensed_modules 再问一次
        if (info.bLicenseValid && info.strModules.isEmpty()) {
            try {                     // 20261031 ZJH 这个键取不到也不影响其余各项
                // 20261031 ZJH 单独取授权模块表（取不到会抛）
                const HalconCpp::HTuple htMods = HalconCpp::HSystem::GetSystem(HalconCpp::HTuple("licensed_modules"));
                QStringList lstMods;  // 逐个模块名
                // 20260929 ZJH 这个键给的是**逐个元素**的模块表，拼成与 current_license_info 同一种写法
                for (Hlong i = 0; i < htMods.Length(); ++i) lstMods << elemToString(htMods[i]);
                info.strModules = lstMods.join(QStringLiteral(" | "));  // 20261031 ZJH 用竖线拼成一格，与上面那一格的写法一致
            } catch (HalconCpp::HException&) {  // 20261031 ZJH 模块键也取不到
                // 20260929 ZJH 取不到就留空
            }
        }
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 连授权信息都查不了
        info.bLicenseValid = false;  // 连查都查不了：按无效报
    }
    return info;                     // 20261031 ZJH 交回取到的各项，没取到的保持缺省
}

// 20261031 ZJH 拼授权那一段文字（关于框与启动摘要共用）：类型 · 最高版本 · 到期说法
QString HalconEngine::licenseText(const HalconRuntimeInfo& info) {
    if (!info.bLicenseValid) return QStringLiteral("授权无效");  // 20260929 ZJH 查不到或 invalid
    // 20260929 ZJH 到期那一段：永久 / 剩几天 / 已过期（或解析不了）三种说法
    QString strExpiry;
    // 20261031 ZJH 永久授权（不分大小写比较）
    if (info.strExpiry.compare(QLatin1String("permanent"), Qt::CaseInsensitive) == 0) {
        strExpiry = QStringLiteral("永久授权");  // 20261031 ZJH 只写永久授权，不提天数
    } else if (info.nDaysToExpiry >= 0) {    // 20261031 ZJH 有期限且没过期：写到期日和剩余天数
        // 20261031 ZJH 到期日照原样写，后面括注还剩几天
        strExpiry = QStringLiteral("%1 到期（还剩 %2 天）").arg(info.strExpiry).arg(info.nDaysToExpiry);
    } else {  // 20261031 ZJH 已过期或解析不了：只写到期日
        // 20261031 ZJH 到期日为空时写「未知」
        strExpiry = QStringLiteral("到期日 %1").arg(info.strExpiry.isEmpty() ? QStringLiteral("未知") : info.strExpiry);
    }
    // 20260929 ZJH 取不到的格子不写（本机开发授权的「最高版本」就是空的，写出来成了「最高  ·」）
    QStringList lstParts;
    if (!info.strLicenseType.isEmpty()) lstParts << info.strLicenseType;  // 20261031 ZJH 有类型才写类型
    // 20261031 ZJH 有最高版本才写「最高 版本号」
    if (!info.strLicensedVersion.isEmpty()) lstParts << QStringLiteral("最高 %1").arg(info.strLicensedVersion);
    lstParts << strExpiry;                        // 20261031 ZJH 到期说法总是写在最后
    return lstParts.join(QStringLiteral(" · "));  // 交回授权那一段
}

// 20261031 ZJH 拼启动日志用的一行摘要：版本、XL 与否、版别、库路径、授权与模块
QString HalconEngine::runtimeSummary(const HalconRuntimeInfo& info) {
    // 20261031 ZJH 版别为空整段省掉，库路径与模块取不到写「未取到」
    return QStringLiteral("HALCON %1（文件版本 %2，%3%4）库 %5；授权 %6；模块 %7")
        .arg(info.strVersion, info.strFileVersion, info.bXl ? QStringLiteral("XL 版") : QStringLiteral("标准版"),
             info.strEdition.isEmpty() ? QString() : QStringLiteral("，%1").arg(info.strEdition),
             info.strLibrary.isEmpty() ? QStringLiteral("（未取到）") : info.strLibrary,
             licenseText(info),
             info.strModules.isEmpty() ? QStringLiteral("（未取到）") : info.strModules);  // 交回一行摘要
}

// 20261031 ZJH init 是否已成功做过（读原子标志）
bool HalconEngine::isInitialized() { return g_bInitialized.load(); }

// 20261031 ZJH 编译期 HALCON 头文件的主次版本号，如「26.5」
QString HalconEngine::versionString() {
    // 20261031 ZJH 取自编译期宏，运行时实际加载的库版本要看 runtimeInfo
    return QStringLiteral("%1.%2").arg(static_cast<int>(HLIB_MAJOR_NUM)).arg(static_cast<int>(HLIB_MINOR_NUM));
}

// 20261031 ZJH 把临时内存缓存策略设进 HALCON（Idle 时连全局缓存一起关）。成功返回真，失败返回假并给 HALCON 错误文本
bool HalconEngine::setMemCachePolicy(MemCachePolicy policy, QString* pErr) {
    try {  // 20261031 ZJH SetSystem 设不上会抛，下面接住
        // 20261031 ZJH 设临时内存缓存，参数值由枚举查表得到
        HalconCpp::HSystem::SetSystem(HalconCpp::HTuple("temporary_mem_cache"), HalconCpp::HTuple(policyValue(policy)));
        // 20260913 ZJH Idle 时把全局缓存也一并关掉：那是另一块「不用也不还」的内存。
        // 其余两档不动 global_mem_cache，保持 HALCON 缺省（exclusive）
        if (policy == MemCachePolicy::Idle)
            HalconCpp::HSystem::SetSystem(HalconCpp::HTuple("global_mem_cache"), HalconCpp::HTuple("idle"));
        return true;  // 20261031 ZJH 策略已设进 HALCON
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH HALCON 拒绝了这个设置
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());  // 20261031 ZJH 交回 HALCON 的错误文本
        return false;  // 20261031 ZJH 没设上，交回假（init 收到后只告警，不中止初始化）
    }
}

// 20261031 ZJH 从 HALCON 读回实际生效的临时内存缓存策略，读不到按 Exclusive 报
HalconEngine::MemCachePolicy HalconEngine::memCachePolicy() {
    try {  // 20261031 ZJH 读不到时在下面按缺省档交回
        // 20260913 ZJH 从 HALCON 读回来而不是读我们自己存的副本：用例要验证的是「真的设进去了」，
        // 读副本只能验证「我们记得自己设过」，那两件事不一样
        // 20260913 ZJH HALCON C++ 绑定：HSystem::GetSystem 是**返回值**形式（不是出参），
        // 且元素的 .S() 要显式转成 const char*——又两处签名坑，与 CLAUDE.md 记的那批同类
        const HalconCpp::HTuple htValue = HalconCpp::HSystem::GetSystem(HalconCpp::HTuple("temporary_mem_cache"));
        // 20261031 ZJH 取读回的第一个元素，转成 QString 好比较
        const QString strValue = QString::fromUtf8(static_cast<const char*>(htValue[0].S()));
        if (strValue == QStringLiteral("idle")) return MemCachePolicy::Idle;  // 20261031 ZJH 缓存关着
        if (strValue == QStringLiteral("shared")) return MemCachePolicy::Shared;  // 20261031 ZJH 全局共用一个缓存池
        return MemCachePolicy::Exclusive;   // exclusive / aggregate / 其它都按「缓存开着」看待
    } catch (HalconCpp::HException&) {      // 20261031 ZJH HALCON 读不出来
        return MemCachePolicy::Exclusive;   // 20261031 ZJH 按 HALCON 缺省档报
    }
}

// 20261031 ZJH 本项目的缺省缓存策略：环境变量给了合法值就用它，否则 Idle
HalconEngine::MemCachePolicy HalconEngine::defaultMemCachePolicy() {
    // 20260913 ZJH 环境变量优先，便于现场不改代码做 A/B（与 QUARTZ_MEM_BUDGET_MB 同一路数）
    const QByteArray baEnv = qgetenv("QUARTZ_HALCON_MEM_CACHE").trimmed().toLower();
    if (baEnv == "exclusive") return MemCachePolicy::Exclusive;  // 20261031 ZJH 切回 HALCON 缺省（每线程各缓存一份）
    if (baEnv == "shared")    return MemCachePolicy::Shared;     // 20261031 ZJH 切到全局共用一个池
    if (baEnv == "idle")      return MemCachePolicy::Idle;       // 20261031 ZJH 显式指定关掉缓存
    // 20260913 ZJH 缺省 Idle：本机实测省 2.58 GB 而吞吐区间完全重叠（见头文件里的数与
    // docs/架构基线-HC4.md）。小图高频负载不适用这条结论，用环境变量切回去再实测
    return MemCachePolicy::Idle;
}

// 20261031 ZJH 设本线程的 HALCON 自动并行线程数，设完读回核对。设上返回真，没设上或抛错返回假并在 pErr 里给原因
bool HalconEngine::setThreadNum(int nThreads, QString* pErr) {
    const Hlong nWant = static_cast<Hlong>(nThreads < 1 ? 1 : nThreads);   // 20261029 ZJH 要设的值（不足 1 按 1）
    try {  // 20261031 ZJH 设置或读回出错都在下面接住
        // 20260903 ZJH tsp_thread_num 是线程专属的设置，thread_num 是全局的；预算按工位线程分配，所以用前者
        HalconCpp::HSystem::SetSystem(HalconCpp::HTuple("tsp_thread_num"), HalconCpp::HTuple(nWant));
        // 20261029 ZJH 审核 A2-18 / A6-3：设完读回核对——各线程的专属预算之和超过逻辑处理器数时，后设的线程 SetSystem 不抛、读回 -1（Q12b 10-15 实测），
        // 20261029 ZJH 这条线程其实按全局 thread_num 跑、与别的线程抢核。原来照样返回真，调用方的 WARN 永远报不出来
        const Hlong nGot = HalconCpp::HSystem::GetSystem("tsp_thread_num")[0].L();   // 20261029 ZJH 本线程此刻生效的值
        if (nGot != nWant) {   // 20261029 ZJH 没设上（或被 HALCON 改成别的）：交回假并带读回值
            // 20261031 ZJH 调用方要原因时才拼错误文本
            if (pErr) {
                // 20261031 ZJH 写明所设值、读回值，并解释读回 -1 的含义
                *pErr = QStringLiteral("tsp_thread_num 设 %1、读回 %2（读回 -1 = 各线程的 HALCON 专属线程预算之和超过了逻辑处理器数、这条线程没设上，按全局 thread_num 跑）")
                            .arg(static_cast<qlonglong>(nWant)).arg(static_cast<qlonglong>(nGot));
            }
            return false;   // 20261029 ZJH 没设成
        }
        return true;   // 20261029 ZJH 设上了
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH SetSystem 或 GetSystem 抛错
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());  // 20261031 ZJH 交回 HALCON 的错误文本
        return false;  // 20261031 ZJH HALCON 报错，按没设成交回
    }
}

// 20261106 ZJH 撑大本线程的区域裁剪范围（见头文件）。AlignSim 实测 11-06：工位线程在 onStarted 设线程数时第一次碰 HALCON，
// 裁剪范围定格 128×128；相机帧在采集线程建，单色图不转灰度不平滑，工位线程从头到尾没建过大图——搜索框被裁成 (0,0)-(127,127)，
// searchMode=roi 一律找不到、算子还报 Ok。不选全局 clip_region=false：负坐标区域、贴边膨胀的面积会变，CropRectangle1 报 #1301
void HalconEngine::ensureRegionClipFits(const HalconCpp::HImage& hoImage) {
    thread_local bool s_bWarned = false;   // 20261106 ZJH 本线程是否已记过一次失败（每帧都调，别刷屏）
    try {  // 20261106 ZJH 问图幅、读写系统参数的 HException 在下面接住
        // 20261106 ZJH 没初始化的句柄 / 空对象：没有图幅可撑，什么都不做（FrameClock 的节拍帧就不带像素）
        if (!hoImage.IsInitialized() || hoImage.CountObj() < 1) return;
        // 20261106 ZJH 图像数组时每张一个宽高：取最大的，一次撑够
        const Hlong nW = hoImage.Width().TupleMax()[0].L();    // 20261106 ZJH 要装下的宽
        const Hlong nH = hoImage.Height().TupleMax()[0].L();   // 20261106 ZJH 要装下的高
        // 20261106 ZJH 只增不减：本线程读过更大的图时不往回压，否则前面那张大图上的区域反而被裁
        if (HalconCpp::HSystem::GetSystem("tsp_width")[0].L() < nW) {
            HalconCpp::HSystem::SetSystem(HalconCpp::HTuple("tsp_width"), HalconCpp::HTuple(nW));    // 20261106 ZJH 只动本线程（tsp_ 前缀）
        }
        // 20261106 ZJH 高同理
        if (HalconCpp::HSystem::GetSystem("tsp_height")[0].L() < nH) {
            HalconCpp::HSystem::SetSystem(HalconCpp::HTuple("tsp_height"), HalconCpp::HTuple(nH));   // 20261106 ZJH 只动本线程
        }
    } catch (HalconCpp::HException& e) {  // 20261106 ZJH 撑不上：区域照旧可能被裁，记下原因，不打断这一轮
        // 20261106 ZJH 每线程只记第一次
        if (!s_bWarned) {
            s_bWarned = true;   // 20261106 ZJH 记过了
            QZ_LOGW("HalconEngine", QStringLiteral("本线程区域裁剪范围撑不到图幅（区域可能被裁成小块、搜索区找不到）：%1")
                                        .arg(QString::fromUtf8(e.ErrorMessage().Text())));
        }
    }
}

}
