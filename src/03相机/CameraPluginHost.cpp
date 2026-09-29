#include "CameraPluginHost.h"
#include "Logger.h"
#include "PathExpand.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <algorithm>
#include <windows.h>

namespace quartz::vision {
namespace {

// 20260904 ZJH 相机插件只导出这两个符号（CameraAbi.h），本文件按名取地址，函数指针类型本地起名以免到处写 reinterpret_cast 的目标类型
using QuartzCameraAbiVersionFn = unsigned int (*)();
using QuartzCameraVTableFn     = const QuartzCameraVTable* (*)();
constexpr const char* kAbiVersionFnName = "quartzCameraAbiVersion";
constexpr const char* kVTableFnName     = "quartzCameraVTable";

// 20260904 ZJH SEH 必须放在没有 C++ 对象（会析构的局部变量）的函数里，否则 MSVC 报 C2712；
// 这一手法照抄 PluginHost.cpp 的 loadLibrarySeh：返回 nullptr 时 *pdwLastError 或 *pdwSehCode 有值
HMODULE loadLibrarySeh(const wchar_t* szPath, DWORD* pdwLastError, DWORD* pdwSehCode) {
    __try {
        HMODULE hModule = LoadLibraryW(szPath);
        if (!hModule) *pdwLastError = GetLastError();
        return hModule;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *pdwSehCode = GetExceptionCode();
        return nullptr;
    }
}

// 20260904 ZJH SetDllDirectoryW 的作用域守卫：strDir 为空时构造函数什么也不做（清单没给运行时目录，
// 多数插件——包括假插件——都是这种情况，直接按默认搜索顺序 LoadLibrary）；析构时无论 LoadLibraryW
// 成功、失败还是被 SEH 接住都会还原，调用侧不必在每条返回路径上都手写 SetDllDirectoryW(nullptr)
class DllDirectoryGuard {
public:
    explicit DllDirectoryGuard(const QString& strDir) : m_bActive(!strDir.isEmpty()) {
        // 20260904 ZJH 走 W 版（T2 评审）：A 版按进程 ANSI 代码页转码，路径含代码页外字符会被静默弄坏成另一个目录，
        // 之后 LoadLibrary 失败会被误诊成「找不到 DLL」；QString 内部就是 UTF-16，utf16() 零转换直通
        if (m_bActive) SetDllDirectoryW(reinterpret_cast<const wchar_t*>(strDir.utf16()));
    }
    ~DllDirectoryGuard() {
        if (m_bActive) SetDllDirectoryW(nullptr);   // 20260904 ZJH 还原成进程默认搜索顺序，不影响后续其它 DLL 的加载
    }
    DllDirectoryGuard(const DllDirectoryGuard&) = delete;
    DllDirectoryGuard& operator=(const DllDirectoryGuard&) = delete;
private:
    const bool m_bActive;
};

// 20260904 ZJH 用同名 .json 清单里的 runtimeDirs 找相机 SDK 的运行时目录：逐项 expandEnv() 展开 ${ENV} 后取
// 第一个真实存在的目录。清单文件缺失或 JSON 损坏都不算错误——假插件就没有运行时依赖、连清单里 runtimeDirs
// 都是空数组——统一按「没有运行时目录」处理，只在缺失/损坏这两种情况下写一条 Debug 日志，方便日后查为什么没生效
QString firstExistingRuntimeDir(const QString& strManifestPath) {
    QFile file(strManifestPath);
    if (!file.open(QIODevice::ReadOnly)) {
        QZ_LOGD("CameraPluginHost", QStringLiteral("清单不存在，按空 runtimeDirs 处理：%1").arg(strManifestPath));
        return QString();
    }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        QZ_LOGD("CameraPluginHost", QStringLiteral("清单 JSON 无效，按空 runtimeDirs 处理：%1（%2）").arg(strManifestPath, parseErr.errorString()));
        return QString();
    }
    const QJsonArray arr = doc.object().value(QStringLiteral("runtimeDirs")).toArray();
    for (const QJsonValue& v : arr) {
        const QString strExpanded = abi::expandEnv(v.toString());
        // 20260904 ZJH 数组项不是字符串（如误填数字/对象）时 toString() 给回空串；显式跳过而不是喂给 QDir("")——
        // 空路径在 Qt 里会被当成当前工作目录，"存在"判断可能意外为真，不能指望它自然被下游挡住
        if (strExpanded.isEmpty()) continue;
        if (QDir(strExpanded).exists()) return strExpanded;   // 20260904 ZJH 取第一个真实存在的目录，其余忽略
    }
    return QString();   // 20260904 ZJH 数组为空，或全部展开后都不存在
}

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

        // 20260904 ZJH 同名 .json 清单：例如 quartz_cam_fake.dll 旁边的 quartz_cam_fake.json；
        // completeBaseName() 去掉最后一段后缀（.dll），拼 .json 得到清单路径
        const QFileInfo fi(strPath);
        const QString strManifest = fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".json");
        const QString strRuntimeDir = firstExistingRuntimeDir(strManifest);

        DWORD dwLastError = 0, dwSehCode = 0;
        const std::wstring wstrPath = strPath.toStdWString();
        HMODULE hModule = nullptr;
        {
            // 20260904 ZJH guard 的生命周期只包住这一次 LoadLibraryW：出这个花括号就还原，不管上面这一次成败
            DllDirectoryGuard guard(strRuntimeDir);
            hModule = loadLibrarySeh(wstrPath.c_str(), &dwLastError, &dwSehCode);
        }
        if (!hModule) {
            if (dwSehCode) {
                rec.strReason = QStringLiteral("LoadLibrary 触发异常 0x%1").arg(dwSehCode, 8, 16, QLatin1Char('0'));
            } else {
                rec.strReason = QStringLiteral("LoadLibrary 失败，错误码 %1").arg(dwLastError);
                // 20260905 ZJH 终审修复波（I5）：126（ERROR_MOD_NOT_FOUND）与 193（ERROR_BAD_EXE_FORMAT）现场
                // 最常见的成因就是清单缺失、或清单里没列全厂商运行时目录——依赖的厂商 DLL 不在系统默认搜索
                // 路径上，或者 32/64 位版本选错了（CLAUDE.md 海康陷阱 #5 同一类问题）。加一句提示，省得现场
                // 对着一个裸错误码去翻 MSDN；宿主本身仍然按系统默认搜索顺序加载，不为品牌内置任何回退目录
                // （S2 设计 §11：清单缺失/损坏时不置目录，只按系统默认顺序 LoadLibrary，Debug 日志说明）
                if (dwLastError == 126 || dwLastError == 193) {
                    rec.strReason += QStringLiteral("（同名 .json 清单缺失或未列出厂商运行时目录时，依赖的厂商 DLL 可能找不到或位数不符）");
                }
            }
            QZ_LOGW("CameraPluginHost", QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        // 20260904 ZJH 加载失败也不卸载——这条反直觉：正常资源管理的直觉是「用不上就释放」，但海康的设备发现
        // 线程一旦被 LoadLibrary 顺带起来，FreeLibrary 会让它在卸载后访问已失效的代码页（类注释②）。所以从
        // hModule 非空这一刻起，不管接下来版本号或函数表核验通不通得过，本函数都不会调 FreeLibrary

        const auto pFnVersion = reinterpret_cast<QuartzCameraAbiVersionFn>(GetProcAddress(hModule, kAbiVersionFnName));
        const auto pFnVTable  = reinterpret_cast<QuartzCameraVTableFn>(GetProcAddress(hModule, kVTableFnName));
        if (!pFnVersion || !pFnVTable) {
            // 20260905 ZJH 终审修复波（M5/⑧）：原来两个符号都缺时报文只点名 kAbiVersionFnName 那一个
            // （三目表达式短路，!pFnVersion 为真就不会看 !pFnVTable 那一支）——现场按报文只修好一个符号，
            // 重新加载还是失败，才会发现另一个也缺。改成把缺的符号名都列出来，一次说清
            QStringList lstMissing;
            if (!pFnVersion) lstMissing << QString::fromLatin1(kAbiVersionFnName);
            if (!pFnVTable)  lstMissing << QString::fromLatin1(kVTableFnName);
            rec.strReason = QStringLiteral("缺少导出函数 %1").arg(lstMissing.join(QStringLiteral("、")));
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
            rec.strReason = QStringLiteral("插件主版本 %1，宿主主版本 %2").arg(nTheirMajor).arg(nHostMajor);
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
            rec.strReason = QStringLiteral("插件次版本 %1 高于宿主 %2").arg(nTheirMinor).arg(nHostMinor);
            QZ_LOGW("CameraPluginHost", QStringLiteral("%1 skipped: %2").arg(strName, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }

        const QuartzCameraVTable* pVt = pFnVTable();
        if (!pVt || !vtableSizeOk(pVt->nStructSize)) {   // 20260929 ZJH M9 C3：≥ 1.0 大小就认（见 vtableSizeOk）
            // 20260904 ZJH nStructSize 是唯一的结构体版本判据：函数表「只准尾部增长」，宿主编译期 sizeof 与插件
            // 运行期上报的 nStructSize 不等，说明两侧用的头不是同一份，不敢按本地布局去读后面的函数指针
            rec.strReason = QStringLiteral("函数表为空或大小不符");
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
            rec.strReason = QStringLiteral("品牌 %1 已由 %2 提供").arg(rec.strBrand, strOwner);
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
