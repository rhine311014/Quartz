#include "PluginDllLoader.h"
#include "Logger.h"
#include "PathExpand.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <string>
#include <windows.h>

// 20260929 ZJH M9 C6a：以下三个手法原样从 CameraPluginHost.cpp 搬来（注释保留原日期），只把日志模块名参数化
namespace quartz::vision {
namespace {

// 20260904 ZJH SEH 必须放在没有 C++ 对象（会析构的局部变量）的函数里，否则 MSVC 报 C2712；
// 这一手法照抄 PluginHost.cpp 的 loadLibrarySeh：返回 nullptr 时 *pdwLastError 或 *pdwSehCode 有值
HMODULE loadLibrarySeh(const wchar_t* szPath, DWORD* pdwLastError, DWORD* pdwSehCode) {
    __try {  // 20261031 ZJH SEH 保护：DLL 初始化代码里出的结构化异常也接得住
        HMODULE hModule = LoadLibraryW(szPath);  // 20261031 ZJH 按宽字符路径加载 DLL
        if (!hModule) *pdwLastError = GetLastError();  // 20261031 ZJH 加载失败：记下系统错误码
        return hModule;  // 20261031 ZJH 成功返回模块句柄，失败为空
    } __except (EXCEPTION_EXECUTE_HANDLER) {           // 20261031 ZJH 接住加载期间的任何结构化异常
        *pdwSehCode = GetExceptionCode();              // 20261031 ZJH 记下异常码
        return nullptr;  // 20261031 ZJH 出异常按加载失败处理
    }
}

// 20260904 ZJH SetDllDirectoryW 的作用域守卫：strDir 为空时构造函数什么也不做（清单没给运行时目录，
// 多数插件——包括假插件——都是这种情况，直接按默认搜索顺序 LoadLibrary）；析构时无论 LoadLibraryW
// 成功、失败还是被 SEH 接住都会还原，调用侧不必在每条返回路径上都手写 SetDllDirectoryW(nullptr)
class DllDirectoryGuard {
public:
    // 20261031 ZJH 构造：目录非空才置进 DLL 搜索路径
    explicit DllDirectoryGuard(const QString& strDir) : m_bActive(!strDir.isEmpty()) {
        // 20260904 ZJH 走 W 版（T2 评审）：A 版按进程 ANSI 代码页转码，路径含代码页外字符会被静默弄坏成另一个目录，
        // 之后 LoadLibrary 失败会被误诊成「找不到 DLL」；QString 内部就是 UTF-16，utf16() 零转换直通
        if (m_bActive) SetDllDirectoryW(reinterpret_cast<const wchar_t*>(strDir.utf16()));
    }
    // 20261031 ZJH 析构：构造时置过才还原
    ~DllDirectoryGuard() {
        if (m_bActive) SetDllDirectoryW(nullptr);   // 20260904 ZJH 还原成进程默认搜索顺序，不影响后续其它 DLL 的加载
    }
    DllDirectoryGuard(const DllDirectoryGuard&) = delete;  // 20261031 ZJH 禁止拷贝：拷出来会多还原一次
    DllDirectoryGuard& operator=(const DllDirectoryGuard&) = delete;  // 20261031 ZJH 禁止拷贝赋值，理由同上
private:
    const bool m_bActive;  // 20261031 ZJH 构造时是否真的置过搜索目录
};

// 20260904 ZJH 用同名 .json 清单里的 runtimeDirs 找厂商 SDK 的运行时目录：逐项 expandEnv() 展开 ${ENV} 后取
// 第一个真实存在的目录。清单文件缺失或 JSON 损坏都不算错误——假插件就没有运行时依赖、连清单里 runtimeDirs
// 都是空数组——统一按「没有运行时目录」处理，只在缺失/损坏这两种情况下写一条 Debug 日志，方便日后查为什么没生效
QString firstExistingRuntimeDir(const QString& strManifestPath, const char* szLogTag) {
    QFile file(strManifestPath);  // 20261031 ZJH 同名清单文件
    if (!file.open(QIODevice::ReadOnly)) {  // 20261031 ZJH 打不开（多半是没有清单）
        // 20261031 ZJH 记调试日志：按没有运行时目录处理
        QZ_LOGD(szLogTag, QStringLiteral("清单不存在，按空 runtimeDirs 处理：%1").arg(strManifestPath));
        return QString();                   // 20261031 ZJH 没有运行时目录
    }
    QJsonParseError parseErr;               // 20261031 ZJH 接 JSON 解析错误
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseErr);  // 20261031 ZJH 读全文件并解析成 JSON
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {           // 20261031 ZJH 解析失败或顶层不是对象
        // 20261031 ZJH 记调试日志：清单损坏，按没有运行时目录处理
        QZ_LOGD(szLogTag, QStringLiteral("清单 JSON 无效，按空 runtimeDirs 处理：%1（%2）").arg(strManifestPath, parseErr.errorString()));
        return QString();  // 20261031 ZJH 没有运行时目录
    }
    const QJsonArray arr = doc.object().value(QStringLiteral("runtimeDirs")).toArray();  // 20261031 ZJH 取 runtimeDirs 数组，缺这个键得空数组
    for (const QJsonValue& v : arr) {  // 20261031 ZJH 按清单里的顺序逐项试
        const QString strExpanded = abi::expandEnv(v.toString());                        // 20261031 ZJH 展开路径里的环境变量
        // 20260904 ZJH 数组项不是字符串（如误填数字/对象）时 toString() 给回空串；显式跳过而不是喂给 QDir("")——
        // 空路径在 Qt 里会被当成当前工作目录，"存在"判断可能意外为真，不能指望它自然被下游挡住
        if (strExpanded.isEmpty()) continue;
        if (QDir(strExpanded).exists()) return strExpanded;   // 20260904 ZJH 取第一个真实存在的目录，其余忽略
    }
    return QString();   // 20260904 ZJH 数组为空，或全部展开后都不存在
}

}  // namespace

// 20261031 ZJH 加载一个设备插件 DLL：清单里的运行时目录临时置进搜索路径，失败时写明原因
void* loadDevicePluginDll(const QString& strPath, const char* szLogTag, QString* pReason) {
    // 20260904 ZJH 同名 .json 清单：例如 quartz_cam_fake.dll 旁边的 quartz_cam_fake.json；
    // completeBaseName() 去掉最后一段后缀（.dll），拼 .json 得到清单路径
    const QFileInfo fi(strPath);
    // 20261031 ZJH 清单与 DLL 同目录、同主名，扩展名换成 .json
    const QString strManifest = fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".json");
    const QString strRuntimeDir = firstExistingRuntimeDir(strManifest, szLogTag);  // 20261031 ZJH 清单里第一个存在的运行时目录，没有为空

    DWORD dwLastError = 0, dwSehCode = 0;  // 20261031 ZJH 加载失败时的系统错误码与 SEH 异常码
    const std::wstring wstrPath = strPath.toStdWString();  // 20261031 ZJH 在 SEH 函数外先转好宽字符路径
    HMODULE hModule = nullptr;             // 20261031 ZJH 加载结果
    {
        // 20260904 ZJH guard 的生命周期只包住这一次 LoadLibraryW：出这个花括号就还原，不管上面这一次成败
        DllDirectoryGuard guard(strRuntimeDir);
        hModule = loadLibrarySeh(wstrPath.c_str(), &dwLastError, &dwSehCode);  // 20261031 ZJH 带 SEH 保护地加载
    }
    if (hModule) return hModule;  // 20261031 ZJH 成功：交出模块句柄，此后常驻、绝不卸载
    if (pReason) {                // 20261031 ZJH 调用方要原因才拼报文
        if (dwSehCode) {          // 20261031 ZJH 加载时出了结构化异常
            *pReason = QStringLiteral("LoadLibrary 触发异常 0x%1").arg(dwSehCode, 8, 16, QLatin1Char('0'));   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        } else {                  // 20261031 ZJH 普通加载失败，按系统错误码报
            *pReason = QStringLiteral("LoadLibrary 失败，错误码 %1").arg(dwLastError);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            // 20260905 ZJH 终审修复波（I5）：126（ERROR_MOD_NOT_FOUND）与 193（ERROR_BAD_EXE_FORMAT）现场
            // 最常见的成因就是清单缺失、或清单里没列全厂商运行时目录——依赖的厂商 DLL 不在系统默认搜索
            // 路径上，或者 32/64 位版本选错了（CLAUDE.md 海康陷阱 #5 同一类问题）。加一句提示，省得现场
            // 对着一个裸错误码去翻 MSDN；宿主本身仍然按系统默认搜索顺序加载，不为品牌内置任何回退目录
            if (dwLastError == 126 || dwLastError == 193) {
                *pReason += QStringLiteral("（同名 .json 清单缺失或未列出厂商运行时目录时，依赖的厂商 DLL 可能找不到或位数不符）");   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
            }
        }
    }
    return nullptr;  // 20261031 ZJH 加载失败
}

// 20261031 ZJH 按名字取导出符号的地址
void* devicePluginSymbol(void* hModule, const char* szName) {
    if (!hModule || !szName) return nullptr;  // 20261031 ZJH 参数无效直接返回空
    return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(hModule), szName));  // 20261031 ZJH 没有这个导出符号时为空
}

}
