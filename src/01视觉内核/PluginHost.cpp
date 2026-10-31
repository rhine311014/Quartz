#include "PluginHost.h"
#include "ExceptionText.h"   // 20260929 ZJH 规范审查 P0-6：注册入口抛异常时取文本（认得 HALCON）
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
    __try {  // 20261031 ZJH 结构化异常保护：DLL 的初始化代码崩了也不带倒宿主
        HMODULE hModule = LoadLibraryW(szPath);  // 20261031 ZJH 按宽字符路径加载 DLL
        if (!hModule) *pdwLastError = GetLastError();  // 20261031 ZJH 加载失败时取系统错误码交给调用方
        return hModule;  // 20261031 ZJH 交回模块句柄，失败为空
    } __except (EXCEPTION_EXECUTE_HANDLER) {           // 20261031 ZJH DllMain 等加载期代码抛了结构化异常
        *pdwSehCode = GetExceptionCode();              // 20261031 ZJH 记下异常码
        return nullptr;  // 20261031 ZJH 告诉调用方没加载成
    }
}

// 20260903 ZJH 常驻句柄表：只进不出，表本身也故意泄漏（静态析构期不能碰它们）
std::vector<HMODULE>& residentModules() {
    static std::vector<HMODULE>* s_pModules = new std::vector<HMODULE>;  // 20261031 ZJH 堆上建、永不释放，避开静态析构顺序问题
    return *s_pModules;  // 20261031 ZJH 交回常驻表
}

}

// 20261031 ZJH 主程序自己的指纹，只构造一次
const abi::ToolPluginAbi& PluginHost::hostFingerprint() {
    static const abi::ToolPluginAbi s_host = abi::makeFingerprint("host", foundation::versionString());  // 20261031 ZJH 在主程序编译单元里展开，记下主程序的编译环境，名字填 host
    return s_host;  // 20261031 ZJH 交回进程内唯一的那一份
}

// 20261031 ZJH 拿插件指纹与宿主指纹逐字段比
QString PluginHost::checkFingerprint(const abi::ToolPluginAbi& theirs) {
    return abi::fingerprintDiff(hostFingerprint(), theirs);  // 20261031 ZJH 交回第一处不等的说明，空串表示合格
}

// 20261031 ZJH 扫描目录、加载全部算子插件并注册，交回本次成功加载的个数
int PluginHost::loadAll(const QString& strDir, ToolRegistry& registry) {
    QDir dir(strDir);  // 20261031 ZJH 插件目录
    if (!dir.exists()) {  // 20261031 ZJH 目录不存在就没有插件可加载
        QZ_LOGW("PluginHost", QStringLiteral("plugin dir missing: %1").arg(strDir));  // 20261031 ZJH 只记警告，不算出错
        return 0;         // 20261031 ZJH 一个都没加载
    }
    // 20260903 ZJH 按文件名排序：加载顺序稳定，重名冲突时输的一方每次都一样
    const QStringList lstFiles = dir.entryList({QStringLiteral("quartz_tool_*.dll")}, QDir::Files, QDir::Name);
    int nLoaded = 0;  // 20261031 ZJH 本次加载成功的个数
    for (const QString& strFile : lstFiles) {  // 20261031 ZJH 逐个处理排好序的插件文件
        const QString strPath = dir.absoluteFilePath(strFile);  // 20261031 ZJH 完整路径，去重与加载都用它
        if (m_setSeen.contains(strPath)) continue;              // 20261031 ZJH 加载过的不再加载
        m_setSeen.insert(strPath);             // 20261031 ZJH 记为已见，后面重复调用会跳过它
        PluginRecord rec;                      // 20261031 ZJH 这个 DLL 的结论，各路分支最后都进记录表
        rec.strFile = strFile;                 // 20261031 ZJH 面板上显示文件名
        DWORD dwLastError = 0, dwSehCode = 0;  // 20261031 ZJH 加载失败的系统错误码与结构化异常码
        const std::wstring wstrPath = strPath.toStdWString();  // 20261031 ZJH LoadLibraryW 要宽字符路径
        HMODULE hModule = loadLibrarySeh(wstrPath.c_str(), &dwLastError, &dwSehCode);               // 20261031 ZJH 在异常保护下加载
        if (!hModule) {                        // 20261031 ZJH 没加载成：记原因、跳过
            rec.strReason = dwSehCode ? QStringLiteral("LoadLibrary 触发异常 0x%1").arg(dwSehCode, 8, 16, QLatin1Char('0'))   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                                      : QStringLiteral("LoadLibrary 失败，错误码 %1").arg(dwLastError);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));    // 20261031 ZJH 日志里留一笔
            m_vecRecords.push_back(rec);        // 20261031 ZJH 结论进记录表
            continue;
        }
        residentModules().push_back(hModule);   // 20260903 ZJH 从这一刻起绝不卸载，哪怕后面指纹不符
        // 20261031 ZJH 取两个约定的导出函数：指纹查询与注册入口
        const auto pAbiFn = reinterpret_cast<abi::QuartzToolAbiFn>(GetProcAddress(hModule, abi::kToolAbiFnName));
        // 20261031 ZJH 注册入口
        const auto pRegFn = reinterpret_cast<abi::QuartzRegisterToolsFn>(GetProcAddress(hModule, abi::kRegisterToolsFnName));
        if (!pAbiFn || !pRegFn) {               // 20261031 ZJH 少了任一个都不是合格的算子插件
            rec.strReason = QStringLiteral("缺少导出函数 %1").arg(QLatin1String(!pAbiFn ? abi::kToolAbiFnName : abi::kRegisterToolsFnName));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));  // 20261031 ZJH 日志里留一笔
            m_vecRecords.push_back(rec);        // 20261031 ZJH 结论进记录表
            continue;
        }
        const abi::ToolPluginAbi* pTheirs = pAbiFn();              // 20261031 ZJH 向插件要它的指纹
        if (!pTheirs) {  // 20261031 ZJH 插件交回空指针，没法比对
            rec.strReason = QStringLiteral("quartzToolAbi 返回空");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            m_vecRecords.push_back(rec);  // 20261031 ZJH 结论进记录表
            continue;
        }
        // 20260903 ZJH 名字与版本读在指纹比对之前是安全的（终审 M1）：这两个字段在结构尾部且偏移固定，
        // 指纹「只准尾部增长」的约定保证新版本只会在它们之后追加字段，老宿主读老偏移永远读到对的位置；
        // nStructSize 只是比对的第一道门（大小不同就不必再逐字段比），不是「读多少字节」的开关。
        // 20260903 ZJH 定长数组不保证 '\0' 结尾（同海康 MVS 规则 #3）：插件把 32 字节填满时裸 fromLatin1 会一直扫到
        // 相邻字段，必须用 qstrnlen 以字段自身 sizeof 为上界
        rec.strName    = QString::fromLatin1(pTheirs->szPluginName,    qstrnlen(pTheirs->szPluginName,    static_cast<qsizetype>(sizeof(pTheirs->szPluginName))));
        // 20261031 ZJH 插件版本，同样按字段大小有界读
        rec.strVersion = QString::fromLatin1(pTheirs->szPluginVersion, qstrnlen(pTheirs->szPluginVersion, static_cast<qsizetype>(sizeof(pTheirs->szPluginVersion))));
        const QString strDiff = checkFingerprint(*pTheirs);           // 20261031 ZJH 逐字段比指纹
        if (!strDiff.isEmpty()) {  // 20261031 ZJH 有不等的字段：拒绝这个插件
            rec.strReason = QStringLiteral("指纹不符：%1").arg(strDiff);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));  // 20261031 ZJH 日志里留一笔
            m_vecRecords.push_back(rec);  // 20261031 ZJH 结论进记录表
            continue;
        }
        // 20260903 ZJH 快照全部类型名而不是只记个数（终审 I1）：个数差说不出「哪几个是这个 DLL 登记的」，
        // 而异常回滚与「登记 0 个」的判定都得按名字来
        const QStringList lstBefore = registry.typeNames();
        const QSet<QString> setBefore(lstBefore.begin(), lstBefore.end());  // 20261031 ZJH 注册前已有的类型名集合
        try {  // 20261031 ZJH 注册函数是插件代码，可能抛异常
            pRegFn(registry);  // 20261031 ZJH 让插件把自己的算子登记进注册表
        } catch (...) {        // 20261031 ZJH 任何 C++ 异常都接住，记下原因
            // 20260929 ZJH 规范审查 P0-6：原来分 std::exception / 其余两支，HALCON 异常只剩「抛非标准异常」。统一取文本
            rec.strReason = QStringLiteral("quartzRegisterTools 抛异常：%1").arg(describeCurrentException());   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        }
        // 20260903 ZJH 差值 = 本次真正进表的类型；正常返回与抛异常两条路都要算它
        QStringList lstDelta;  // 20261031 ZJH 本次新进表的类型名
        for (const QString& strType : registry.typeNames()) {  // 20261031 ZJH 逐个看注册后的类型名
            if (!setBefore.contains(strType)) lstDelta << strType;  // 20261031 ZJH 注册前没有的就是本插件登记的
        }
        if (!rec.strReason.isEmpty()) {                        // 20261031 ZJH 注册时抛过异常：整个插件算没加载
            // 20260903 ZJH 登记到一半抛的异常：已进表的那半个插件必须撤掉，否则面板写「已跳过」而注册表里还留着它的工厂，
            // 方案文件按类型名一 create 就会走进一个从未被宿主接纳的 DLL
            for (const QString& strType : lstDelta) registry.unregisterTool(strType);
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));  // 20261031 ZJH 日志里留一笔
            m_vecRecords.push_back(rec);  // 20261031 ZJH 结论进记录表
            continue;
        }
        if (lstDelta.isEmpty()) {         // 20261031 ZJH 一个类型都没进表
            // 20260903 ZJH 一个都没登上也算失败（终审 I1）：插件把 registerTool 的失败吞了时，宿主只能从「表没变大」看出来
            rec.strReason = QStringLiteral("登记 0 个算子（类型名可能已被占用或注册函数未调用 registerTool）");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            rec.bLoaded = false;          // 20261031 ZJH 明确记为没加载
            QZ_LOGW("PluginHost", QStringLiteral("%1 skipped: %2").arg(strFile, rec.strReason));  // 20261031 ZJH 日志里留一笔
            m_vecRecords.push_back(rec);  // 20261031 ZJH 结论进记录表
            continue;
        }
        rec.nToolsRegistered = static_cast<int>(lstDelta.size());  // 20261031 ZJH 记下本插件登记了几个算子
        rec.bLoaded = true;  // 20261031 ZJH 加载并注册成功
        ++nLoaded;           // 20261031 ZJH 成功个数加一
        // 20261031 ZJH 日志记下插件名、版本与算子个数
        QZ_LOGI("PluginHost", QStringLiteral("%1 loaded: %2 %3, %4 tool(s)").arg(strFile, rec.strName, rec.strVersion).arg(rec.nToolsRegistered));
        m_vecRecords.push_back(rec);  // 20261031 ZJH 结论进记录表
    }
    return nLoaded;                   // 20261031 ZJH 交回本次成功加载的个数
}

}
