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
using QuartzMotionVTableFn     = const QuartzMotionVTable* (*)();     // 20261031 ZJH 插件导出的「取函数表」函数的指针类型
constexpr const char* kAbiVersionFnName = "quartzMotionAbiVersion";   // 20261014 ZJH 版本号函数名
constexpr const char* kVTableFnName     = "quartzMotionVTable";       // 20261014 ZJH 函数表函数名
constexpr const char* kLogTag           = "MotionPluginHost";         // 20261014 ZJH 日志模块名

// 20261014 ZJH Q11b 评审 A-I4：1.0 的必需函数缺了哪些（逗号隔开；空 = 都在）。中止尤其不能缺——视觉放弃之后要停得住轴；
// 可空的只有列设备（enumerate）、连没连着（isConnected）、轴名（axisName）、复位故障（resetFault），见 MotionAbi.h
QString missingRequired(const QuartzMotionVTable* pVt) {
    QStringList lst;   // 20261014 ZJH 缺的函数名
    if (!pVt->brand) lst << QStringLiteral("brand");  // 20261031 ZJH 必需：品牌名（登记要用）
    if (!pVt->create) lst << QStringLiteral("create");  // 20261031 ZJH 必需：建实例
    if (!pVt->destroy) lst << QStringLiteral("destroy");  // 20261031 ZJH 必需：毁实例
    if (!pVt->open) lst << QStringLiteral("open");        // 20261031 ZJH 必需：打开设备
    if (!pVt->close) lst << QStringLiteral("close");      // 20261031 ZJH 必需：关闭设备
    if (!pVt->axisCount) lst << QStringLiteral("axisCount");  // 20261031 ZJH 必需：轴数
    if (!pVt->moveAbs) lst << QStringLiteral("moveAbs");      // 20261031 ZJH 必需：下发绝对目标
    if (!pVt->readPos) lst << QStringLiteral("readPos");      // 20261031 ZJH 必需：读实际位置
    if (!pVt->status) lst << QStringLiteral("status");        // 20261031 ZJH 必需：读状态
    if (!pVt->halt) lst << QStringLiteral("halt");            // 20261031 ZJH 必需：中止（视觉放弃后停轴要靠它）
    return lst.join(QStringLiteral(", "));   // 20261014 ZJH 交回
}
}  // namespace

// 20261031 ZJH 扫描目录里的运动插件 DLL：逐个加载，核版本、函数表与必需函数，按品牌登记，返回本次成功加载的个数
int MotionPluginHost::loadAll(const QString& strDir) {
    QDir dir(strDir);   // 20261014 ZJH 插件目录
    if (!dir.exists()) {  // 20261031 ZJH 插件目录不存在
        QZ_LOGW(kLogTag, QStringLiteral("plugin dir missing: %1").arg(strDir));   // 20261014 ZJH 没部署运动插件是正常场景：只警告
        return 0;         // 20261031 ZJH 一个都没加载
    }
    QStringList lstFiles = dir.entryList({QStringLiteral("*.dll")}, QDir::Files);   // 20261014 ZJH 目录里的 DLL
    std::sort(lstFiles.begin(), lstFiles.end());   // 20261014 ZJH 加载顺序可复现：同品牌两个插件谁赢不取决于文件系统遍历顺序
    int nLoaded = 0;   // 20261014 ZJH 本次加载成功的个数
    for (const QString& strName : lstFiles) {                    // 20261031 ZJH 逐个处理
        const QString strPath = dir.absoluteFilePath(strName);   // 20261014 ZJH 绝对路径
        if (m_setSeen.contains(strPath)) continue;                // 20261014 ZJH 同一文件绝不加载两次
        m_setSeen.insert(strPath);  // 20261031 ZJH 记下已处理过
        MotionPluginRecord rec;   // 20261014 ZJH 这个 DLL 的结论
        rec.strFile = strPath;    // 20261031 ZJH 记全路径
        void* hModule = loadDevicePluginDll(strPath, kLogTag, &rec.strReason);   // 20261014 ZJH 加载（失败时原因写进记录）
        if (!hModule) {           // 20261031 ZJH 加载失败
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));  // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);  // 20261031 ZJH 失败也记一条，面板能看到为什么没加载
            continue;
        }
        // 20261014 ZJH 从这里起模块常驻到进程退出：后面核验不过也不卸载（厂商驱动可能已起后台线程）
        const auto pFnVersion = reinterpret_cast<QuartzMotionAbiVersionFn>(devicePluginSymbol(hModule, kAbiVersionFnName));
        // 20261031 ZJH 再取函数表入口的地址，两个缺一个都不认
        const auto pFnVTable  = reinterpret_cast<QuartzMotionVTableFn>(devicePluginSymbol(hModule, kVTableFnName));
        if (!pFnVersion || !pFnVTable) {  // 20261031 ZJH 导出符号不全
            QStringList lstMissing;   // 20261014 ZJH 缺的符号都列出来，一次说清
            if (!pFnVersion) lstMissing << QString::fromLatin1(kAbiVersionFnName);                   // 20261031 ZJH 缺版本号函数就点它的名
            if (!pFnVTable)  lstMissing << QString::fromLatin1(kVTableFnName);                       // 20261031 ZJH 缺函数表函数就点它的名
            rec.strReason = QStringLiteral("缺少导出函数 %1").arg(lstMissing.join(QStringLiteral("、")));   // 20261014 ZJH 只进日志 / 无头标准输出（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));          // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);  // 20261031 ZJH 记下这条未加载的结论
            continue;
        }
        const unsigned int nTheirVersion = pFnVersion();                                   // 20261014 ZJH 插件自报版本
        const unsigned int nTheirMajor = QUARTZ_MOTION_ABI_MAJOR(nTheirVersion);           // 20261014 ZJH 插件主版本
        const unsigned int nTheirMinor = QUARTZ_MOTION_ABI_MINOR(nTheirVersion);           // 20261014 ZJH 插件次版本
        const unsigned int nHostMajor  = QUARTZ_MOTION_ABI_MAJOR(QUARTZ_MOTION_ABI_VERSION);   // 20261014 ZJH 宿主主版本
        const unsigned int nHostMinor  = QUARTZ_MOTION_ABI_MINOR(QUARTZ_MOTION_ABI_VERSION);   // 20261014 ZJH 宿主次版本
        rec.strVersion = QStringLiteral("%1.%2").arg(nTheirMajor).arg(nTheirMinor);            // 20261031 ZJH 记成「主.次」给面板看
        if (nTheirMajor != nHostMajor) {   // 20261014 ZJH 主版本不同：函数表布局可能不兼容
            rec.strReason = QStringLiteral("插件主版本 %1，宿主主版本 %2").arg(nTheirMajor).arg(nHostMajor);   // 20261014 ZJH 只进日志（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));         // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);  // 20261031 ZJH 记下这条未加载的结论
            continue;
        }
        if (nTheirMinor > nHostMinor) {   // 20261014 ZJH 插件可以旧、不可以比宿主新（它可能依赖宿主不认识的尾部字段）
            rec.strReason = QStringLiteral("插件次版本 %1 高于宿主 %2").arg(nTheirMinor).arg(nHostMinor);   // 20261014 ZJH 只进日志（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));        // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);               // 20261031 ZJH 记下这条未加载的结论
            continue;
        }
        const QuartzMotionVTable* pVt = pFnVTable();   // 20261014 ZJH 函数表
        if (!pVt || !vtableSizeOk(pVt->nStructSize)) {      // 20261031 ZJH 函数表为空或大小不认
            rec.strReason = QStringLiteral("函数表为空或大小不符");   // 20261014 ZJH 只进日志（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));  // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);                    // 20261031 ZJH 记下这条未加载的结论
            continue;
        }
        // 20261014 ZJH Q11b 评审 A-I4：必需函数缺了不登记（照旧不卸载），点名缺哪个——别等到第一次停轴才发现停不了
        if (const QString strMissing = missingRequired(pVt); !strMissing.isEmpty()) {
            rec.strReason = QStringLiteral("插件缺函数 %1").arg(strMissing);   // 20261014 ZJH 只进日志（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));  // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);                  // 20261031 ZJH 记下这条未加载的结论
            continue;
        }
        rec.strBrand = QString::fromUtf8(pVt->brand());   // 20261014 ZJH 插件自报品牌（上面已核过不空）
        if (rec.strBrand.isEmpty()) {                    // 20261031 ZJH 报了空品牌：无法登记
            rec.strReason = QStringLiteral("插件没报品牌名");   // 20261014 ZJH 只进日志（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));  // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);                 // 20261031 ZJH 记下这条未加载的结论
            continue;
        }
        if (m_mapByBrand.contains(rec.strBrand)) {   // 20261014 ZJH 品牌已被文件名排序更靠前的插件登记：点名是谁
            // 20261031 ZJH 找已加载且同品牌的那条记录
            const auto itOwner = std::find_if(m_vecRecords.cbegin(), m_vecRecords.cend(),
                                              [&rec](const MotionPluginRecord& r) { return r.bLoaded && r.strBrand == rec.strBrand; });
            rec.strReason = QStringLiteral("品牌 %1 已由 %2 提供").arg(rec.strBrand, itOwner != m_vecRecords.cend() ? itOwner->strFile : QStringLiteral("?"));   // 20261014 ZJH 只进日志（i18n: skip）
            QZ_LOGW(kLogTag, QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));  // 20261031 ZJH 记警告：跳过及原因
            m_vecRecords.push_back(rec);          // 20261031 ZJH 记下这条未加载的结论
            continue;
        }
        m_mapByBrand.insert(rec.strBrand, pVt);   // 20261014 ZJH 登记
        rec.bLoaded = true;                       // 20261031 ZJH 标记加载成功
        ++nLoaded;  // 20261031 ZJH 计入本次成功个数
        // 20261031 ZJH 记信息日志：已加载，带品牌与版本
        QZ_LOGI(kLogTag, QStringLiteral("%1 loaded: brand=%2 version=%3").arg(strName, rec.strBrand, rec.strVersion));
        m_vecRecords.push_back(rec);              // 20261031 ZJH 记下这条成功的结论
    }
    return nLoaded;   // 20261014 ZJH 本次加载成功的个数
}

// 20261031 ZJH 函数表大小认不认
bool MotionPluginHost::vtableSizeOk(unsigned int nStructSize) {
    // 20261014 ZJH 至少是 1.0 的大小（不然缺函数）、不超过宿主这一版（超了就是比宿主新的布局）
    return nStructSize >= static_cast<unsigned int>(QUARTZ_MOTION_VTABLE_SIZE_V10) &&
           nStructSize <= static_cast<unsigned int>(sizeof(QuartzMotionVTable));
}

// 20261031 ZJH 按品牌取已登记的函数表
const QuartzMotionVTable* MotionPluginHost::vtableOf(const QString& strBrand) const {
    const auto it = m_mapByBrand.constFind(strBrand);                   // 20261014 ZJH 按品牌找
    return it == m_mapByBrand.constEnd() ? nullptr : it.value();        // 20261014 ZJH 没有 = 空
}

// 20261031 ZJH 已登记的品牌列表
QStringList MotionPluginHost::brands() const {
    return m_mapByBrand.keys();   // 20261014 ZJH QMap 的键天然有序
}

}
