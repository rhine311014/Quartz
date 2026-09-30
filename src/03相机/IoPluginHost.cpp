#include "IoPluginHost.h"
#include "Logger.h"
#include "PluginDllLoader.h"   // 20260929 ZJH 设备插件共用的加载手法（清单运行时目录、SEH、绝不卸载）

#include <QDir>
#include <algorithm>

namespace quartz::vision {
namespace {
// 20260929 ZJH IO 插件只导出这两个符号（IoAbi.h）
using QuartzIoAbiVersionFn = unsigned int (*)();
using QuartzIoVTableFn     = const QuartzIoVTable* (*)();
constexpr const char* kAbiVersionFnName = "quartzIoAbiVersion";
constexpr const char* kVTableFnName     = "quartzIoVTable";
constexpr const char* kLogTag           = "IoPluginHost";
}  // namespace

int IoPluginHost::loadAll(const QString& strDir) {
    QDir dir(strDir);
    if (!dir.exists()) {
        QZ_LOGW(kLogTag, QStringLiteral("plugin dir missing: %1").arg(strDir));   // 没部署 IO 插件是正常场景：只警告
        return 0;
    }
    QStringList lstFiles = dir.entryList({QStringLiteral("*.dll")}, QDir::Files);
    std::sort(lstFiles.begin(), lstFiles.end());   // 加载顺序可复现：同品牌两个插件谁赢不取决于文件系统遍历顺序
    int nLoaded = 0;
    for (const QString& strName : lstFiles) {
        const QString strPath = dir.absoluteFilePath(strName);
        if (m_setSeen.contains(strPath)) continue;   // 同一文件绝不加载两次
        m_setSeen.insert(strPath);
        IoPluginRecord rec;
        rec.strFile = strPath;
        void* hModule = loadDevicePluginDll(strPath, kLogTag, &rec.strReason);
        if (!hModule) {
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        // 从这里起模块常驻到进程退出：后面核验不过也不卸载（厂商驱动可能已起后台线程）
        const auto pFnVersion = reinterpret_cast<QuartzIoAbiVersionFn>(devicePluginSymbol(hModule, kAbiVersionFnName));
        const auto pFnVTable  = reinterpret_cast<QuartzIoVTableFn>(devicePluginSymbol(hModule, kVTableFnName));
        if (!pFnVersion || !pFnVTable) {
            QStringList lstMissing;   // 缺的符号都列出来，一次说清
            if (!pFnVersion) lstMissing << QString::fromLatin1(kAbiVersionFnName);
            if (!pFnVTable)  lstMissing << QString::fromLatin1(kVTableFnName);
            rec.strReason = QStringLiteral("缺少导出函数 %1").arg(lstMissing.join(QStringLiteral("、")));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        const unsigned int nTheirVersion = pFnVersion();
        const unsigned int nTheirMajor = QUARTZ_IO_ABI_MAJOR(nTheirVersion);
        const unsigned int nTheirMinor = QUARTZ_IO_ABI_MINOR(nTheirVersion);
        const unsigned int nHostMajor  = QUARTZ_IO_ABI_MAJOR(QUARTZ_IO_ABI_VERSION);
        const unsigned int nHostMinor  = QUARTZ_IO_ABI_MINOR(QUARTZ_IO_ABI_VERSION);
        rec.strVersion = QStringLiteral("%1.%2").arg(nTheirMajor).arg(nTheirMinor);
        if (nTheirMajor != nHostMajor) {
            rec.strReason = QStringLiteral("插件主版本 %1，宿主主版本 %2").arg(nTheirMajor).arg(nHostMajor);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        if (nTheirMinor > nHostMinor) {   // 插件可以旧、不可以比宿主新（它可能依赖宿主不认识的尾部字段）
            rec.strReason = QStringLiteral("插件次版本 %1 高于宿主 %2").arg(nTheirMinor).arg(nHostMinor);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        const QuartzIoVTable* pVt = pFnVTable();
        if (!pVt || !vtableSizeOk(pVt->nStructSize)) {
            rec.strReason = QStringLiteral("函数表为空或大小不符");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        rec.strBrand = QString::fromUtf8(pVt->brand ? pVt->brand() : "");
        if (rec.strBrand.isEmpty()) {
            rec.strReason = QStringLiteral("插件没报品牌名");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        if (m_mapByBrand.contains(rec.strBrand)) {   // 品牌已被文件名排序更靠前的插件登记：点名是谁
            const auto itOwner = std::find_if(m_vecRecords.cbegin(), m_vecRecords.cend(),
                                              [&rec](const IoPluginRecord& r) { return r.bLoaded && r.strBrand == rec.strBrand; });
            rec.strReason = QStringLiteral("品牌 %1 已由 %2 提供").arg(rec.strBrand, itOwner != m_vecRecords.cend() ? itOwner->strFile : QStringLiteral("?"));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        m_mapByBrand.insert(rec.strBrand, pVt);
        rec.bLoaded = true;
        ++nLoaded;
        QZ_LOGI(kLogTag, QStringLiteral("%1 loaded: brand=%2 version=%3").arg(strName, rec.strBrand, rec.strVersion));
        m_vecRecords.push_back(rec);
    }
    return nLoaded;
}

bool IoPluginHost::vtableSizeOk(unsigned int nStructSize) {
    return nStructSize >= static_cast<unsigned int>(QUARTZ_IO_VTABLE_SIZE_V10) &&
           nStructSize <= static_cast<unsigned int>(sizeof(QuartzIoVTable));
}

const QuartzIoVTable* IoPluginHost::vtableOf(const QString& strBrand) const {
    const auto it = m_mapByBrand.constFind(strBrand);
    return it == m_mapByBrand.constEnd() ? nullptr : it.value();
}

QStringList IoPluginHost::brands() const {
    return m_mapByBrand.keys();
}

}
