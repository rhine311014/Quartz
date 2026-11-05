#include "IoPluginHost.h"
#include "Logger.h"
#include "PluginDllLoader.h"   // 20260929 ZJH 设备插件共用的加载手法（清单运行时目录、SEH、绝不卸载）

#include <QDir>
#include <algorithm>

namespace quartz::vision {
namespace {
// 20260929 ZJH IO 插件只导出这两个符号（IoAbi.h）
using QuartzIoAbiVersionFn = unsigned int (*)();
using QuartzIoVTableFn     = const QuartzIoVTable* (*)();  // 20261031 ZJH 插件导出的「取函数表」函数的指针类型
constexpr const char* kAbiVersionFnName = "quartzIoAbiVersion";  // 20261031 ZJH 导出的版本号函数名
constexpr const char* kVTableFnName     = "quartzIoVTable";      // 20261031 ZJH 导出的函数表函数名
constexpr const char* kLogTag           = "IoPluginHost";        // 20261031 ZJH 日志模块名
}  // namespace

// 20261031 ZJH 扫描目录里的 IO 插件 DLL：逐个加载、核版本与函数表、按品牌登记，返回本次成功加载的个数
int IoPluginHost::loadAll(const QString& strDir) {
    QDir dir(strDir);  // 20261031 ZJH 插件目录
    if (!dir.exists()) {  // 20261031 ZJH 插件目录不存在
        QZ_LOGW(kLogTag, QStringLiteral("plugin dir missing: %1").arg(strDir));   // 没部署 IO 插件是正常场景：只警告
        return 0;         // 20261031 ZJH 一个都没加载
    }
    QStringList lstFiles = dir.entryList({QStringLiteral("*.dll")}, QDir::Files);  // 20261031 ZJH 目录里的全部 DLL 文件名
    std::sort(lstFiles.begin(), lstFiles.end());   // 加载顺序可复现：同品牌两个插件谁赢不取决于文件系统遍历顺序
    int nLoaded = 0;  // 20261031 ZJH 本次成功加载的个数
    for (const QString& strName : lstFiles) {        // 20261031 ZJH 逐个处理
        const QString strPath = dir.absoluteFilePath(strName);  // 20261031 ZJH 绝对路径：用于去重，也记进记录
        if (m_setSeen.contains(strPath)) continue;   // 同一文件绝不加载两次
        m_setSeen.insert(strPath);                   // 20261031 ZJH 记下已处理过
        IoPluginRecord rec;  // 20261031 ZJH 这个 DLL 的结论，成败都记进记录表
        rec.strFile = strPath;                       // 20261031 ZJH 记全路径
        void* hModule = loadDevicePluginDll(strPath, kLogTag, &rec.strReason);  // 20261031 ZJH 加载 DLL，失败原因写进记录
        if (!hModule) {      // 20261031 ZJH 加载失败
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));  // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);  // 20261031 ZJH 失败也记一条，面板能看到为什么没加载
            continue;
        }
        // 从这里起模块常驻到进程退出：后面核验不过也不卸载（厂商驱动可能已起后台线程）
        const auto pFnVersion = reinterpret_cast<QuartzIoAbiVersionFn>(devicePluginSymbol(hModule, kAbiVersionFnName));
        // 20261031 ZJH 再取函数表入口的地址，两个缺一个都不认
        const auto pFnVTable  = reinterpret_cast<QuartzIoVTableFn>(devicePluginSymbol(hModule, kVTableFnName));
        if (!pFnVersion || !pFnVTable) {  // 20261031 ZJH 导出符号不全
            QStringList lstMissing;   // 缺的符号都列出来，一次说清
            if (!pFnVersion) lstMissing << QString::fromLatin1(kAbiVersionFnName);                   // 20261031 ZJH 缺版本号函数就点它的名
            if (!pFnVTable)  lstMissing << QString::fromLatin1(kVTableFnName);                       // 20261031 ZJH 缺函数表函数就点它的名
            rec.strReason = QStringLiteral("缺少导出函数 %1").arg(lstMissing.join(QStringLiteral("、")));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));          // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);  // 20261031 ZJH 记下这条未加载的结论
            continue;
        }
        const unsigned int nTheirVersion = pFnVersion();  // 20261031 ZJH 插件自报的 ABI 版本号
        const unsigned int nTheirMajor = QUARTZ_IO_ABI_MAJOR(nTheirVersion);  // 20261031 ZJH 插件的主版本
        const unsigned int nTheirMinor = QUARTZ_IO_ABI_MINOR(nTheirVersion);  // 20261031 ZJH 插件的次版本
        const unsigned int nHostMajor  = QUARTZ_IO_ABI_MAJOR(QUARTZ_IO_ABI_VERSION);  // 20261031 ZJH 宿主编译时的主版本
        const unsigned int nHostMinor  = QUARTZ_IO_ABI_MINOR(QUARTZ_IO_ABI_VERSION);  // 20261031 ZJH 宿主编译时的次版本
        rec.strVersion = QStringLiteral("%1.%2").arg(nTheirMajor).arg(nTheirMinor);   // 20261031 ZJH 记成「主.次」给面板看
        if (nTheirMajor != nHostMajor) {  // 20261031 ZJH 主版本不同：布局不兼容，不加载
            rec.strReason = QStringLiteral("插件主版本 %1，宿主主版本 %2").arg(nTheirMajor).arg(nHostMajor);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));         // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);  // 20261031 ZJH 记下这条未加载的结论
            continue;
        }
        if (nTheirMinor > nHostMinor) {   // 插件可以旧、不可以比宿主新（它可能依赖宿主不认识的尾部字段）
            rec.strReason = QStringLiteral("插件次版本 %1 高于宿主 %2").arg(nTheirMinor).arg(nHostMinor);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));        // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);  // 20261031 ZJH 记下这条未加载的结论
            continue;
        }
        const QuartzIoVTable* pVt = pFnVTable();            // 20261031 ZJH 取插件的函数表
        if (!pVt || !vtableSizeOk(pVt->nStructSize)) {      // 20261031 ZJH 函数表为空或大小不认
            rec.strReason = QStringLiteral("函数表为空或大小不符");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));  // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);                    // 20261031 ZJH 记下这条未加载的结论
            continue;
        }
        rec.strBrand = QString::fromUtf8(pVt->brand ? pVt->brand() : "");  // 20261031 ZJH 插件自报的品牌名，没有这个函数按空串
        if (rec.strBrand.isEmpty()) {                    // 20261031 ZJH 没报品牌：无法登记
            rec.strReason = QStringLiteral("插件没报品牌名");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));  // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);                 // 20261031 ZJH 记下这条未加载的结论
            continue;
        }
        if (m_mapByBrand.contains(rec.strBrand)) {   // 品牌已被文件名排序更靠前的插件登记：点名是谁
            // 20261031 ZJH 找已加载且同品牌的那条记录
            const auto itOwner = std::find_if(m_vecRecords.cbegin(), m_vecRecords.cend(),
                                              [&rec](const IoPluginRecord& r) { return r.bLoaded && r.strBrand == rec.strBrand; });
            rec.strReason = QStringLiteral("品牌 %1 已由 %2 提供").arg(rec.strBrand, itOwner != m_vecRecords.cend() ? itOwner->strFile : QStringLiteral("?"));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));  // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);  // 20261031 ZJH 记下这条未加载的结论
            continue;
        }
        m_mapByBrand.insert(rec.strBrand, pVt);  // 20261031 ZJH 按品牌登记函数表
        rec.bLoaded = true;                      // 20261031 ZJH 标记加载成功
        ++nLoaded;  // 20261031 ZJH 计入本次成功个数
        // 20261031 ZJH 记信息日志：已加载，带品牌与版本
        QZ_LOGI(kLogTag, QStringLiteral("%1 loaded: brand=%2 version=%3").arg(strName, rec.strBrand, rec.strVersion));
        m_vecRecords.push_back(rec);             // 20261031 ZJH 记下这条成功的结论
    }
    return nLoaded;  // 20261031 ZJH 返回本次成功加载的个数
}

// 20261031 ZJH 函数表大小认不认：不小于 1.0 大小且不大于宿主这一版
bool IoPluginHost::vtableSizeOk(unsigned int nStructSize) {
    // 20261031 ZJH 两个条件都满足才认
    return nStructSize >= static_cast<unsigned int>(QUARTZ_IO_VTABLE_SIZE_V10) &&
           nStructSize <= static_cast<unsigned int>(sizeof(QuartzIoVTable));
}

// 20261031 ZJH 按品牌取已登记的函数表
const QuartzIoVTable* IoPluginHost::vtableOf(const QString& strBrand) const {
    const auto it = m_mapByBrand.constFind(strBrand);  // 20261031 ZJH 在品牌表里查
    return it == m_mapByBrand.constEnd() ? nullptr : it.value();  // 20261031 ZJH 找不到返回空
}

// 20261031 ZJH 已登记的品牌列表
QStringList IoPluginHost::brands() const {
    return m_mapByBrand.keys();  // 20261031 ZJH 品牌表的键就是品牌名（QMap 按字符串升序给出）
}

}
