// 20261014 ZJH Q11b-T1 运动控制器插件宿主（照 IoPluginHost.cpp：同一套加载与核验规则，原因句只进日志 / 无头标准输出、留中文）
#include "MotionPluginHost.h"
#include "Logger.h"
#include "PluginDllLoader.h"   // 20261014 ZJH 设备插件共用的加载手法（清单运行时目录、SEH、绝不卸载）

#include <QDir>
#include <algorithm>

namespace quartz::vision {
namespace {
// 20261014 ZJH 运动插件只导出这两个符号（MotionAbi.h）
using QuartzMotionAbiVersionFn = unsigned int (*)();
using QuartzMotionVTableFn     = const QuartzMotionVTable* (*)();
constexpr const char* kAbiVersionFnName = "quartzMotionAbiVersion";   // 20261014 ZJH 版本号函数名
constexpr const char* kVTableFnName     = "quartzMotionVTable";       // 20261014 ZJH 函数表函数名
constexpr const char* kLogTag           = "MotionPluginHost";         // 20261014 ZJH 日志模块名

// 20261014 ZJH Q11b 评审 A-I4：1.0 的必需函数缺了哪些（逗号隔开；空 = 都在）。中止尤其不能缺——视觉放弃之后要停得住轴；
// 可空的只有列设备（enumerate）、连没连着（isConnected）、轴名（axisName）、复位故障（resetFault），见 MotionAbi.h
QString missingRequired(const QuartzMotionVTable* pVt) {
    QStringList lst;   // 20261014 ZJH 缺的函数名
    if (!pVt->brand) lst << QStringLiteral("brand");
    if (!pVt->create) lst << QStringLiteral("create");
    if (!pVt->destroy) lst << QStringLiteral("destroy");
    if (!pVt->open) lst << QStringLiteral("open");
    if (!pVt->close) lst << QStringLiteral("close");
    if (!pVt->axisCount) lst << QStringLiteral("axisCount");
    if (!pVt->moveAbs) lst << QStringLiteral("moveAbs");
    if (!pVt->readPos) lst << QStringLiteral("readPos");
    if (!pVt->status) lst << QStringLiteral("status");
    if (!pVt->halt) lst << QStringLiteral("halt");
    return lst.join(QStringLiteral(", "));   // 20261014 ZJH 交回
}
}  // namespace

int MotionPluginHost::loadAll(const QString& strDir) {
    QDir dir(strDir);   // 20261014 ZJH 插件目录
    if (!dir.exists()) {
        QZ_LOGW(kLogTag, QStringLiteral("plugin dir missing: %1").arg(strDir));   // 20261014 ZJH 没部署运动插件是正常场景：只警告
        return 0;
    }
    QStringList lstFiles = dir.entryList({QStringLiteral("*.dll")}, QDir::Files);   // 20261014 ZJH 目录里的 DLL
    std::sort(lstFiles.begin(), lstFiles.end());   // 20261014 ZJH 加载顺序可复现：同品牌两个插件谁赢不取决于文件系统遍历顺序
    int nLoaded = 0;   // 20261014 ZJH 本次加载成功的个数
    for (const QString& strName : lstFiles) {
        const QString strPath = dir.absoluteFilePath(strName);   // 20261014 ZJH 绝对路径
        if (m_setSeen.contains(strPath)) continue;                // 20261014 ZJH 同一文件绝不加载两次
        m_setSeen.insert(strPath);
        MotionPluginRecord rec;   // 20261014 ZJH 这个 DLL 的结论
        rec.strFile = strPath;
        void* hModule = loadDevicePluginDll(strPath, kLogTag, &rec.strReason);   // 20261014 ZJH 加载（失败时原因写进记录）
        if (!hModule) {
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        // 20261014 ZJH 从这里起模块常驻到进程退出：后面核验不过也不卸载（厂商驱动可能已起后台线程）
        const auto pFnVersion = reinterpret_cast<QuartzMotionAbiVersionFn>(devicePluginSymbol(hModule, kAbiVersionFnName));
        const auto pFnVTable  = reinterpret_cast<QuartzMotionVTableFn>(devicePluginSymbol(hModule, kVTableFnName));
        if (!pFnVersion || !pFnVTable) {
            QStringList lstMissing;   // 20261014 ZJH 缺的符号都列出来，一次说清
            if (!pFnVersion) lstMissing << QString::fromLatin1(kAbiVersionFnName);
            if (!pFnVTable)  lstMissing << QString::fromLatin1(kVTableFnName);
            rec.strReason = QStringLiteral("缺少导出函数 %1").arg(lstMissing.join(QStringLiteral("、")));   // 20261014 ZJH 只进日志 / 无头标准输出（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        const unsigned int nTheirVersion = pFnVersion();                                   // 20261014 ZJH 插件自报版本
        const unsigned int nTheirMajor = QUARTZ_MOTION_ABI_MAJOR(nTheirVersion);           // 20261014 ZJH 插件主版本
        const unsigned int nTheirMinor = QUARTZ_MOTION_ABI_MINOR(nTheirVersion);           // 20261014 ZJH 插件次版本
        const unsigned int nHostMajor  = QUARTZ_MOTION_ABI_MAJOR(QUARTZ_MOTION_ABI_VERSION);   // 20261014 ZJH 宿主主版本
        const unsigned int nHostMinor  = QUARTZ_MOTION_ABI_MINOR(QUARTZ_MOTION_ABI_VERSION);   // 20261014 ZJH 宿主次版本
        rec.strVersion = QStringLiteral("%1.%2").arg(nTheirMajor).arg(nTheirMinor);
        if (nTheirMajor != nHostMajor) {   // 20261014 ZJH 主版本不同：函数表布局可能不兼容
            rec.strReason = QStringLiteral("插件主版本 %1，宿主主版本 %2").arg(nTheirMajor).arg(nHostMajor);   // 20261014 ZJH 只进日志（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        if (nTheirMinor > nHostMinor) {   // 20261014 ZJH 插件可以旧、不可以比宿主新（它可能依赖宿主不认识的尾部字段）
            rec.strReason = QStringLiteral("插件次版本 %1 高于宿主 %2").arg(nTheirMinor).arg(nHostMinor);   // 20261014 ZJH 只进日志（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        const QuartzMotionVTable* pVt = pFnVTable();   // 20261014 ZJH 函数表
        if (!pVt || !vtableSizeOk(pVt->nStructSize)) {
            rec.strReason = QStringLiteral("函数表为空或大小不符");   // 20261014 ZJH 只进日志（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        // 20261014 ZJH Q11b 评审 A-I4：必需函数缺了不登记（照旧不卸载），点名缺哪个——别等到第一次停轴才发现停不了
        if (const QString strMissing = missingRequired(pVt); !strMissing.isEmpty()) {
            rec.strReason = QStringLiteral("插件缺函数 %1").arg(strMissing);   // 20261014 ZJH 只进日志（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        rec.strBrand = QString::fromUtf8(pVt->brand());   // 20261014 ZJH 插件自报品牌（上面已核过不空）
        if (rec.strBrand.isEmpty()) {
            rec.strReason = QStringLiteral("插件没报品牌名");   // 20261014 ZJH 只进日志（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        if (m_mapByBrand.contains(rec.strBrand)) {   // 20261014 ZJH 品牌已被文件名排序更靠前的插件登记：点名是谁
            const auto itOwner = std::find_if(m_vecRecords.cbegin(), m_vecRecords.cend(),
                                              [&rec](const MotionPluginRecord& r) { return r.bLoaded && r.strBrand == rec.strBrand; });
            rec.strReason = QStringLiteral("品牌 %1 已由 %2 提供").arg(rec.strBrand, itOwner != m_vecRecords.cend() ? itOwner->strFile : QStringLiteral("?"));   // 20261014 ZJH 只进日志（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        m_mapByBrand.insert(rec.strBrand, pVt);   // 20261014 ZJH 登记
        rec.bLoaded = true;
        ++nLoaded;
        QZ_LOGI(kLogTag, QStringLiteral("%1 loaded: brand=%2 version=%3").arg(strName, rec.strBrand, rec.strVersion));
        m_vecRecords.push_back(rec);
    }
    return nLoaded;   // 20261014 ZJH 本次加载成功的个数
}

bool MotionPluginHost::vtableSizeOk(unsigned int nStructSize) {
    // 20261014 ZJH 至少是 1.0 的大小（不然缺函数）、不超过宿主这一版（超了就是比宿主新的布局）
    return nStructSize >= static_cast<unsigned int>(QUARTZ_MOTION_VTABLE_SIZE_V10) &&
           nStructSize <= static_cast<unsigned int>(sizeof(QuartzMotionVTable));
}

const QuartzMotionVTable* MotionPluginHost::vtableOf(const QString& strBrand) const {
    const auto it = m_mapByBrand.constFind(strBrand);                   // 20261014 ZJH 按品牌找
    return it == m_mapByBrand.constEnd() ? nullptr : it.value();        // 20261014 ZJH 没有 = 空
}

QStringList MotionPluginHost::brands() const {
    return m_mapByBrand.keys();   // 20261014 ZJH QMap 的键天然有序
}

}
