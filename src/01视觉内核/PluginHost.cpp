#include "PluginHost.h"
#include "Foundation.h"
#include "Logger.h"
#include <QDir>
#include <QFileInfo>
#include <vector>
#include <windows.h>

namespace quartz::vision {
namespace {

// 20260903 ZJH SEH 必须放在没有 C++ 对象（会析构的局部变量）的函数里，否则 MSVC 报 C2712；
// 返回 nullptr 时 *pdwLastError 或 *pdwSehCode 有值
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

// 20260903 ZJH 常驻句柄表：只进不出，表本身也故意泄漏（静态析构期不能碰它们）
std::vector<HMODULE>& residentModules() {
    static std::vector<HMODULE>* s_pModules = new std::vector<HMODULE>;
    return *s_pModules;
}

}

const abi::ToolPluginAbi& PluginHost::hostFingerprint() {
    static const abi::ToolPluginAbi s_host = abi::makeFingerprint("host", foundation::versionString());
    return s_host;
}

QString PluginHost::checkFingerprint(const abi::ToolPluginAbi& theirs) {
    return abi::fingerprintDiff(hostFingerprint(), theirs);
}

int PluginHost::loadAll(const QString& strDir, ToolRegistry& registry) {
    QDir dir(strDir);
    if (!dir.exists()) {
        QZ_LOGW("PluginHost", QStringLiteral("plugin dir missing: %1").arg(strDir));
        return 0;
    }
    // 20260903 ZJH 按文件名排序：加载顺序稳定，重名冲突时输的一方每次都一样
    const QStringList lstFiles = dir.entryList({QStringLiteral("quartz_tool_*.dll")}, QDir::Files, QDir::Name);
    int nLoaded = 0;
    for (const QString& strFile : lstFiles) {
        const QString strPath = dir.absoluteFilePath(strFile);
        if (m_setSeen.contains(strPath)) continue;
        m_setSeen.insert(strPath);
        PluginRecord rec;
        rec.strFile = strFile;
        DWORD dwLastError = 0, dwSehCode = 0;
        const std::wstring wstrPath = strPath.toStdWString();
        HMODULE hModule = loadLibrarySeh(wstrPath.c_str(), &dwLastError, &dwSehCode);
        if (!hModule) {
            rec.strReason = dwSehCode ? QStringLiteral("LoadLibrary 触发异常 0x%1").arg(dwSehCode, 8, 16, QLatin1Char('0'))
                                      : QStringLiteral("LoadLibrary 失败，错误码 %1").arg(dwLastError);
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        residentModules().push_back(hModule);   // 20260903 ZJH 从这一刻起绝不卸载，哪怕后面指纹不符
        const auto pAbiFn = reinterpret_cast<abi::QuartzToolAbiFn>(GetProcAddress(hModule, abi::kToolAbiFnName));
        const auto pRegFn = reinterpret_cast<abi::QuartzRegisterToolsFn>(GetProcAddress(hModule, abi::kRegisterToolsFnName));
        if (!pAbiFn || !pRegFn) {
            rec.strReason = QStringLiteral("缺少导出函数 %1").arg(QLatin1String(!pAbiFn ? abi::kToolAbiFnName : abi::kRegisterToolsFnName));
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        const abi::ToolPluginAbi* pTheirs = pAbiFn();
        if (!pTheirs) {
            rec.strReason = QStringLiteral("quartzToolAbi 返回空");
            m_vecRecords.push_back(rec);
            continue;
        }
        // 20260903 ZJH 先只读 nStructSize 再决定读多少：对方结构更小时不能整个拷贝
        rec.strName    = QString::fromLatin1(pTheirs->szPluginName);
        rec.strVersion = QString::fromLatin1(pTheirs->szPluginVersion);
        const QString strDiff = checkFingerprint(*pTheirs);
        if (!strDiff.isEmpty()) {
            rec.strReason = QStringLiteral("指纹不符：%1").arg(strDiff);
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        const int nBefore = registry.count();
        try {
            pRegFn(registry);
        } catch (const std::exception& e) {
            rec.strReason = QStringLiteral("quartzRegisterTools 抛异常：%1").arg(QString::fromUtf8(e.what()));
        } catch (...) {
            rec.strReason = QStringLiteral("quartzRegisterTools 抛非标准异常");
        }
        if (!rec.strReason.isEmpty()) {
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        rec.nToolsRegistered = registry.count() - nBefore;
        rec.bLoaded = true;
        ++nLoaded;
        QZ_LOGI("PluginHost", QStringLiteral("%1 loaded: %2 %3, %4 tool(s)").arg(strFile, rec.strName, rec.strVersion).arg(rec.nToolsRegistered));
        m_vecRecords.push_back(rec);
    }
    return nLoaded;
}

}
