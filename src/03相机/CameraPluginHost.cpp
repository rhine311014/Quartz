#include "CameraPluginHost.h"
#include "Logger.h"
#include "PathExpand.h"
#include "PluginDllLoader.h"   // 20260929 ZJH M9 C6a：设备插件共用的加载手法
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <algorithm>

namespace quartz::vision {
namespace {

// 20260904 ZJH 相机插件只导出这两个符号（CameraAbi.h），本文件按名取地址，函数指针类型本地起名以免到处写 reinterpret_cast 的目标类型
using QuartzCameraAbiVersionFn = unsigned int (*)();
using QuartzCameraVTableFn     = const QuartzCameraVTable* (*)();
constexpr const char* kAbiVersionFnName = "quartzCameraAbiVersion";
constexpr const char* kVTableFnName     = "quartzCameraVTable";

// 20260929 ZJH M9 C6a：SEH 加载、DLL 目录守卫、清单取运行时目录三段挪进 PluginDllLoader（IO 宿主共用），见该文件

}  // namespace

int CameraPluginHost::loadAll(const QString& strDir) {
    QDir dir(strDir);
    if (!dir.exists()) {
        // 20260904 ZJH 目录不存在是正常场景（例如尚未部署任何相机插件），不算错误，只警告并返回 0
        QZ_LOGW("CameraPluginHost", QStringLiteral("plugin dir missing: %1").arg(strDir));
        return 0;
    }
    // 20260904 ZJH 按文件名排序：加载顺序必须可复现，否则同品牌两个插件谁赢取决于文件系统遍历顺序这种偶然因素
    QStringList lstFiles = dir.entryList({QStringLiteral("*.dll")}, QDir::Files);
    std::sort(lstFiles.begin(), lstFiles.end());

    int nLoaded = 0;
    for (const QString& strName : lstFiles) {
        const QString strPath = dir.absoluteFilePath(strName);   // 20260904 ZJH 绝对路径：既用于去重判断，也是记录里的「DLL 全路径」
        if (m_setSeen.contains(strPath)) continue;                // 20260904 ZJH 同一文件绝不加载两次：不记录、不计数（类注释③）
        m_setSeen.insert(strPath);

        CameraPluginRecord rec;
        rec.strFile = strPath;

        // 20260929 ZJH M9 C6a：同名清单取运行时目录、LoadLibrary 包 SEH、126 / 193 的清单提示都挪进 PluginDllLoader（IO 宿主共用）
        void* hModule = loadDevicePluginDll(strPath, "CameraPluginHost", &rec.strReason);
        if (!hModule) {
            QZ_LOGW("CameraPluginHost", QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        // 20260904 ZJH 加载失败也不卸载——这条反直觉：正常资源管理的直觉是「用不上就释放」，但海康的设备发现
        // 线程一旦被 LoadLibrary 顺带起来，FreeLibrary 会让它在卸载后访问已失效的代码页（类注释②）。所以从
        // hModule 非空这一刻起，不管接下来版本号或函数表核验通不通得过，本函数都不会调 FreeLibrary

        const auto pFnVersion = reinterpret_cast<QuartzCameraAbiVersionFn>(devicePluginSymbol(hModule, kAbiVersionFnName));
        const auto pFnVTable  = reinterpret_cast<QuartzCameraVTableFn>(devicePluginSymbol(hModule, kVTableFnName));
        if (!pFnVersion || !pFnVTable) {
            // 20260905 ZJH 终审修复波（M5/⑧）：原来两个符号都缺时报文只点名 kAbiVersionFnName 那一个
            // （三目表达式短路，!pFnVersion 为真就不会看 !pFnVTable 那一支）——现场按报文只修好一个符号，
            // 重新加载还是失败，才会发现另一个也缺。改成把缺的符号名都列出来，一次说清
            QStringList lstMissing;
            if (!pFnVersion) lstMissing << QString::fromLatin1(kAbiVersionFnName);
            if (!pFnVTable)  lstMissing << QString::fromLatin1(kVTableFnName);
            rec.strReason = QStringLiteral("缺少导出函数 %1").arg(lstMissing.join(QStringLiteral("、")));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW("CameraPluginHost", QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }

        const unsigned int nTheirVersion = pFnVersion();
        const unsigned int nTheirMajor   = QUARTZ_CAM_ABI_MAJOR(nTheirVersion);
        const unsigned int nHostMajor    = QUARTZ_CAM_ABI_MAJOR(QUARTZ_CAMERA_ABI_VERSION);
        rec.strVersion = QStringLiteral("%1.%2").arg(nTheirMajor).arg(QUARTZ_CAM_ABI_MINOR(nTheirVersion));
        if (nTheirMajor != nHostMajor) {
            // 20260904 ZJH 只比主版本：次版本插件可以低于宿主（S2 设计 §3），现场换驱动不必要求整套软件同版本重编
            rec.strReason = QStringLiteral("插件主版本 %1，宿主主版本 %2").arg(nTheirMajor).arg(nHostMajor);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW("CameraPluginHost", QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        // 20260905 ZJH 终审修复波（M6）：次版本插件只准小于等于宿主（S2 设计 §3 原文："低 16 位（次版本）
        // 插件可小于等于宿主"）——这条此前没有代码落实，只比了主版本。次版本插件更高意味着它可能依赖了
        // 宿主这个次版本还不认识的结构体尾部字段（v1 约定「函数表只准尾部增长」）或回调语义，宿主按自己
        // 旧版本的字段布局去读会读到不认识的内容，不是"插件更新就该更兼容"这种直觉——反过来才对，插件必须
        // 兼容宿主，不能要求宿主兼容插件
        const unsigned int nTheirMinor = QUARTZ_CAM_ABI_MINOR(nTheirVersion);
        const unsigned int nHostMinor  = QUARTZ_CAM_ABI_MINOR(QUARTZ_CAMERA_ABI_VERSION);
        if (nTheirMinor > nHostMinor) {
            rec.strReason = QStringLiteral("插件次版本 %1 高于宿主 %2").arg(nTheirMinor).arg(nHostMinor);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW("CameraPluginHost", QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }

        const QuartzCameraVTable* pVt = pFnVTable();
        if (!pVt || !vtableSizeOk(pVt->nStructSize)) {   // 20260929 ZJH M9 C3：≥ 1.0 大小就认（见 vtableSizeOk）
            // 20260904 ZJH nStructSize 是唯一的结构体版本判据：函数表「只准尾部增长」，宿主编译期 sizeof 与插件
            // 运行期上报的 nStructSize 不等，说明两侧用的头不是同一份，不敢按本地布局去读后面的函数指针
            rec.strReason = QStringLiteral("函数表为空或大小不符");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW("CameraPluginHost", QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }

        rec.strBrand = QString::fromUtf8(pVt->brand());
        if (m_mapByBrand.contains(rec.strBrand)) {
            // 20260904 ZJH 品牌已被更早（文件名排序更靠前）的插件登记：从已有记录里查是谁抢先的，报文直接点名，
            // 不是含糊的「重复」——现场排查「为什么这个品牌没生效」时，点名哪个文件赢了能省一次翻日志
            const auto itOwner = std::find_if(m_vecRecords.cbegin(), m_vecRecords.cend(), [&rec](const CameraPluginRecord& r) {
                return r.bLoaded && r.strBrand == rec.strBrand;
            });
            const QString strOwner = (itOwner != m_vecRecords.cend()) ? itOwner->strFile : QStringLiteral("?");
            rec.strReason = QStringLiteral("品牌 %1 已由 %2 提供").arg(rec.strBrand, strOwner);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW("CameraPluginHost", QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }

        m_mapByBrand.insert(rec.strBrand, pVt);
        rec.bLoaded = true;
        ++nLoaded;
        QZ_LOGI("CameraPluginHost", QStringLiteral("%1 loaded: brand=%2 version=%3").arg(strName, rec.strBrand, rec.strVersion));
        m_vecRecords.push_back(rec);
    }
    return nLoaded;
}

// 20260929 ZJH M9 C3（裁定 M9-b，S2 设计 §3 :88-89 早就写好的方向）：原来要求 nStructSize 与宿主 sizeof 严格相等，
// 函数表一在尾部加字段（1.1 的 getFeatureInfo）所有旧插件就全被拒——违背「现场换驱动不必整套重编」的初衷。
// 改为：≥ 1.0 大小就认（新版函数指针用前判空）；比宿主这一版还大说明插件用了宿主不认识的更新头，照旧拒
bool CameraPluginHost::vtableSizeOk(unsigned int nStructSize) {
    return nStructSize >= static_cast<unsigned int>(QUARTZ_CAMERA_VTABLE_SIZE_V10) &&
           nStructSize <= static_cast<unsigned int>(sizeof(QuartzCameraVTable));
}

const QuartzCameraVTable* CameraPluginHost::vtableOf(const QString& strBrand) const {
    const auto it = m_mapByBrand.constFind(strBrand);
    return (it == m_mapByBrand.constEnd()) ? nullptr : it.value();   // 20260904 ZJH 找不到返回 nullptr，调用方按空指针判断品牌未装
}

QStringList CameraPluginHost::brands() const {
    return m_mapByBrand.keys();
}

}
