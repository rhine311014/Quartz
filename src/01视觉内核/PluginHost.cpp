#include "PluginHost.h"
#include "Foundation.h"
#include "Logger.h"
#include <QByteArray>   // 20260903 ZJH qstrnlen：定长名字数组要有界读（终审 M1）
#include <QDir>
#include <QFileInfo>
#include <QStringList>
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
            rec.strReason = dwSehCode ? QStringLiteral("LoadLibrary 触发异常 0x%1").arg(dwSehCode, 8, 16, QLatin1Char('0'))   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                                      : QStringLiteral("LoadLibrary 失败，错误码 %1").arg(dwLastError);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        residentModules().push_back(hModule);   // 20260903 ZJH 从这一刻起绝不卸载，哪怕后面指纹不符
        const auto pAbiFn = reinterpret_cast<abi::QuartzToolAbiFn>(GetProcAddress(hModule, abi::kToolAbiFnName));
        const auto pRegFn = reinterpret_cast<abi::QuartzRegisterToolsFn>(GetProcAddress(hModule, abi::kRegisterToolsFnName));
        if (!pAbiFn || !pRegFn) {
            rec.strReason = QStringLiteral("缺少导出函数 %1").arg(QLatin1String(!pAbiFn ? abi::kToolAbiFnName : abi::kRegisterToolsFnName));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        const abi::ToolPluginAbi* pTheirs = pAbiFn();
        if (!pTheirs) {
            rec.strReason = QStringLiteral("quartzToolAbi 返回空");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            m_vecRecords.push_back(rec);
            continue;
        }
        // 20260903 ZJH 名字与版本读在指纹比对之前是安全的（终审 M1）：这两个字段在结构尾部且偏移固定，
        // 指纹「只准尾部增长」的约定保证新版本只会在它们之后追加字段，老宿主读老偏移永远读到对的位置；
        // nStructSize 只是比对的第一道门（大小不同就不必再逐字段比），不是「读多少字节」的开关。
        // 20260903 ZJH 定长数组不保证 '\0' 结尾（同海康 MVS 规则 #3）：插件把 32 字节填满时裸 fromLatin1 会一直扫到
        // 相邻字段，必须用 qstrnlen 以字段自身 sizeof 为上界
        rec.strName    = QString::fromLatin1(pTheirs->szPluginName,    qstrnlen(pTheirs->szPluginName,    static_cast<qsizetype>(sizeof(pTheirs->szPluginName))));
        rec.strVersion = QString::fromLatin1(pTheirs->szPluginVersion, qstrnlen(pTheirs->szPluginVersion, static_cast<qsizetype>(sizeof(pTheirs->szPluginVersion))));
        const QString strDiff = checkFingerprint(*pTheirs);
        if (!strDiff.isEmpty()) {
            rec.strReason = QStringLiteral("指纹不符：%1").arg(strDiff);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        // 20260903 ZJH 快照全部类型名而不是只记个数（终审 I1）：个数差说不出「哪几个是这个 DLL 登记的」，
        // 而异常回滚与「登记 0 个」的判定都得按名字来
        const QStringList lstBefore = registry.typeNames();
        const QSet<QString> setBefore(lstBefore.begin(), lstBefore.end());
        try {
            pRegFn(registry);
        } catch (const std::exception& e) {
            rec.strReason = QStringLiteral("quartzRegisterTools 抛异常：%1").arg(QString::fromUtf8(e.what()));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        } catch (...) {
            rec.strReason = QStringLiteral("quartzRegisterTools 抛非标准异常");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        }
        // 20260903 ZJH 差值 = 本次真正进表的类型；正常返回与抛异常两条路都要算它
        QStringList lstDelta;
        for (const QString& strType : registry.typeNames()) {
            if (!setBefore.contains(strType)) lstDelta << strType;
        }
        if (!rec.strReason.isEmpty()) {
            // 20260903 ZJH 登记到一半抛的异常：已进表的那半个插件必须撤掉，否则面板写「已跳过」而注册表里还留着它的工厂，
            // 方案文件按类型名一 create 就会走进一个从未被宿主接纳的 DLL
            for (const QString& strType : lstDelta) registry.unregisterTool(strType);
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        if (lstDelta.isEmpty()) {
            // 20260903 ZJH 一个都没登上也算失败（终审 I1）：插件把 registerTool 的失败吞了时，宿主只能从「表没变大」看出来
            rec.strReason = QStringLiteral("登记 0 个算子（类型名可能已被占用或注册函数未调用 registerTool）");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            rec.bLoaded = false;
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));
            m_vecRecords.push_back(rec);
            continue;
        }
        rec.nToolsRegistered = static_cast<int>(lstDelta.size());
        rec.bLoaded = true;
        ++nLoaded;
        QZ_LOGI("PluginHost", QStringLiteral("%1 loaded: %2 %3, %4 tool(s)").arg(strFile, rec.strName, rec.strVersion).arg(rec.nToolsRegistered));
        m_vecRecords.push_back(rec);
    }
    return nLoaded;
}

}
