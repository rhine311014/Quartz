// 20261020 ZJH Q15c-P1（设计 docs/superpowers/specs/2026-10-20-quartz-q15c-tcp-text-design.md R3，取舍 C-k）：出厂示例通讯插件「事件记录」。
// 只要监视：每个事件写一行进实例日志（设备窗口「通讯」页看得到），可选按日追加到文件。照 MERLIC 示例插件 event-logger。
// 这份源码也是脚手架 scripts/new_comm_plugin.ps1 的模板：标了【改这里】的几处就是写一个新插件要改的地方；
// 其余（函数表、实例的起停、事件循环的收尾）照抄即可。线程约定、事件与动作的 JSON 见 CommAbi.h 与 docs/SDK-插件.md §10。
// 不链 Qt（取舍 C-a）：只用 C++ 标准库 + Win32，JSON 用 CommPluginKit.h
#include "CommAbi.h"
#include "CommPluginKit.h"

#include <windows.h>   // 20261020 ZJH 程序目录（GetModuleFileNameW）、本地时间、UTF-8 → 宽字符路径

#include <atomic>
#include <cstdio>
#include <cwchar>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>   // 20261020 ZJH std::size
#include <new>        // 20261020 ZJH std::nothrow
#include <string>
#include <thread>

namespace {   // 20261020 ZJH 本文件私有（只导出 CommAbi.h 的两个符号）

namespace kit = quartz::commkit;

// ===========================================================================
// 【改这里】插件的名字、版本、说明、能力、参数声明、校验
// ===========================================================================
constexpr const char* kName = "eventlogger";   // 20261020 ZJH 插件名（配置里 plugin 键用；全小写、不带空格，别和别的插件重名）
constexpr const char* kVersion = "1.0.0";      // 20261020 ZJH 插件自己的版本（显示用）

const char* pluginName() { return kName; }
const char* pluginVersion() { return kVersion; }
const char* pluginDescription() { return "事件记录（示例）：每个事件写进实例日志，可选按日写文件"; }   // 20261020 ZJH 一句话说明（添加菜单的悬停）
// 20261020 ZJH 能做什么：只收事件（要发动作就再或上 QUARTZ_COMM_ACCESS_CONTROL，并看下面事件循环里注释掉的示范）
unsigned int pluginCapabilities() { return QUARTZ_COMM_ACCESS_MONITOR; }

// 20261020 ZJH 参数声明（JSON 数组；页面按它生成编辑器、宿主按它收拾配置）：类别空的归「常规」，同类别的在一个可折叠组里
const char* pluginParamSpecs() {
    return R"([{"key":"events","title":"记哪些事件","type":"enum","default":"all",)"
           R"("items":[{"value":"all","title":"全部"},{"value":"results","title":"只记结果"},{"value":"state","title":"状态、配方与错误"}]},)"
           R"({"key":"toFile","title":"写文件","category":"文件","type":"bool","default":false,"hint":"按日追加到 <目录>/<实例名>_年月日.log"},)"
           R"({"key":"dir","title":"目录","category":"文件","type":"text","default":"","hint":"空 = 程序目录下的 logs/comm_events"}])";
}

// 20261020 ZJH 校验一份配置（每改一项页面就调一次：要快、不碰外部资源）：写 {messages, fields, disabled}，返回需要的字节数。
// 函数表的入口一律接住异常（C 边界上不许漏：漏出去宿主当插件崩了、拉黑这个实例，评审 A-M8）
int validateImpl(const char* szConfig, char* pOut, int nOutBytes) {
    kit::InstanceConfig cfg;   // 20261020 ZJH 读出来的配置
    std::string strErr;        // 20261020 ZJH 读不出的原因
    std::string strJson;       // 20261020 ZJH 结论
    if (!kit::parseInstanceConfig(szConfig, &cfg, &strErr)) {
        // 20261020 ZJH 宿主给的配置读不出（不该发生）：整体报错
        strJson = R"({"messages":[{"level":"error","text":)" + kit::jsonQuote("配置读不出：" + strErr) + "}]}";
    } else if (!cfg.paramBool("toFile")) {
        strJson = R"({"disabled":["dir"]})";   // 20261020 ZJH 不写文件：目录压灰
    } else {
        strJson = "{}";                        // 20261020 ZJH 没有要说的
    }
    return quartzCommPutStr(pOut, nOutBytes, strJson.c_str());
}
int pluginValidate(const char* szConfig, char* pOut, int nOutBytes) {
    try {
        return validateImpl(szConfig, pOut, nOutBytes);
    } catch (...) {
        return quartzCommPutStr(pOut, nOutBytes, R"({"messages":[{"level":"error","text":"校验时插件内部出错"}]})");
    }
}

// ===========================================================================
// 实例
// ===========================================================================
// 20261020 ZJH 一个实例（宿主 create 一次、可以 start / stop 多次）
struct LoggerInst {
    const QuartzCommHostApi* pApi = nullptr;   // 20261020 ZJH 宿主表（start 到 stop 返回之间有效）
    kit::InstanceConfig      cfg;              // 20261020 ZJH 这一次起的配置（拷下来的）
    std::string              strFilter;        // 20261020 ZJH 记哪些：all / results / state
    bool                     bToFile = false;  // 20261020 ZJH 写不写文件
    std::filesystem::path    dir;              // 20261020 ZJH 文件目录
    bool                     bFileWarned = false;   // 20261020 ZJH 写文件失败已经报过一次（不刷屏）
    std::ofstream            file;             // 20261020 ZJH 当天的日志文件（按天保持打开：评审 A-M7，原来每个事件开关一次）
    std::wstring             strFileDay;       // 20261020 ZJH 打开的是哪一天的
    std::thread              thr;              // 20261020 ZJH 事件线程
    std::atomic<bool>        bStop{false};     // 20261020 ZJH 要停
};

// 20261020 ZJH UTF-8 → 宽字符（Windows 的文件路径）
std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);   // 20261020 ZJH 要多少个宽字符
    std::wstring w(static_cast<size_t>(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

// 20261020 ZJH 宽字符 → UTF-8（路径写进日志）
std::string narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);   // 20261020 ZJH 要多少字节
    std::string s(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

// 20261020 ZJH 程序目录（quartz.exe 所在）
std::filesystem::path exeDir() {
    wchar_t sz[MAX_PATH * 2] = {};   // 20261020 ZJH 路径
    const DWORD n = GetModuleFileNameW(nullptr, sz, static_cast<DWORD>(std::size(sz)));
    return std::filesystem::path(std::wstring(sz, n)).parent_path();
}

// 20261020 ZJH 实例名做文件名：Windows 不许的字符换成下划线
std::wstring fileSafe(const std::string& strName) {
    std::wstring w = widen(strName.empty() ? std::string("instance") : strName);
    for (wchar_t& c : w) {
        if (c < 0x20 || wcschr(L"\\/:*?\"<>|", c)) c = L'_';
    }
    return w;
}

// 20261020 ZJH 本地时间：日期（文件名）与时刻（行首）
void localStamp(std::wstring* pDay, std::string* pTime) {
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    wchar_t szDay[16] = {};
    swprintf(szDay, std::size(szDay), L"%04u%02u%02u", static_cast<unsigned>(st.wYear), static_cast<unsigned>(st.wMonth), static_cast<unsigned>(st.wDay));
    char szTime[16] = {};
    snprintf(szTime, sizeof(szTime), "%02u:%02u:%02u.%03u", static_cast<unsigned>(st.wHour), static_cast<unsigned>(st.wMinute), static_cast<unsigned>(st.wSecond),
             static_cast<unsigned>(st.wMilliseconds));
    *pDay = szDay;
    *pTime = szTime;
}

// 20261020 ZJH 追加一行到当天的文件（换了一天就换文件）；每行刷一次、失败当场发现、只报一次
void appendFile(LoggerInst* p, const std::string& strLine) {
    std::wstring strDay;    // 20261020 ZJH 年月日
    std::string strTime;    // 20261020 ZJH 时刻
    localStamp(&strDay, &strTime);
    const std::filesystem::path path = p->dir / (fileSafe(p->cfg.strName) + L"_" + strDay + L".log");   // 20261020 ZJH 当天的文件
    // 20261020 ZJH 没开着、或日子变了：换文件（二进制追加：UTF-8 原样、换行自己写）
    if (!p->file.is_open() || p->strFileDay != strDay) {
        p->file.close();
        p->file.clear();
        std::error_code ec;   // 20261020 ZJH 建目录的错（不抛）
        std::filesystem::create_directories(p->dir, ec);
        p->file.open(path, std::ios::app | std::ios::binary);
        p->strFileDay = strDay;
    }
    if (p->file) {
        p->file << strTime << ' ' << strLine << "\r\n";
        p->file.flush();   // 20261020 ZJH 每行刷：盘满、断电时少丢，失败在这里就能看到（不等关文件）
    }
    // 20261020 ZJH 写不进去（目录没权限、盘满）：实例日志里报一次、关掉文件（下一行再试开），之后照样记实例日志
    if (!p->file) {
        if (!p->bFileWarned) kit::hostLog(p->pApi, QUARTZ_COMM_LOG_WARN, "写不进日志文件：" + narrow(path.wstring()));
        p->bFileWarned = true;
        p->file.close();
        p->file.clear();
    }
}

// 20261020 ZJH 【改这里】这一类事件记不记
bool wanted(const std::string& strFilter, int nType) {
    if (strFilter == "results") return nType == QUARTZ_COMM_EVENT_RESULT_READY;   // 20261020 ZJH 只记结果
    if (strFilter == "state") {   // 20261020 ZJH 状态、配方与错误
        return nType == QUARTZ_COMM_EVENT_STATE_CHANGED || nType == QUARTZ_COMM_EVENT_RECIPE_PREPARED || nType == QUARTZ_COMM_EVENT_RECIPE_UNPREPARED ||
               nType == QUARTZ_COMM_EVENT_ERROR;
    }
    return true;   // 20261020 ZJH 全部
}

// 20261020 ZJH 事件线程：等事件 → 处理；收到 Shutdown 或要停就退出
void eventLoop(LoggerInst* p) {
    kit::hostLog(p->pApi, QUARTZ_COMM_LOG_INFO, "开始记录事件");
    while (!p->bStop.load()) {
        int nType = QUARTZ_COMM_EVENT_NONE;   // 20261020 ZJH 事件类型
        const char* szJson = p->pApi->waitEvent(p->pApi->pCtx, 100, &nType);   // 20261020 ZJH 最多等 100 ms（要停时最多晚这么久）
        if (!szJson) continue;                                  // 20261020 ZJH 超时：再等
        if (nType == QUARTZ_COMM_EVENT_SHUTDOWN) break;         // 20261020 ZJH 宿主要停了：收尾退出
        // 20261020 ZJH 【改这里】处理事件。szJson 只有效到下一次 waitEvent，要留就拷；不认识的类型与字段一律忽略
        if (!wanted(p->strFilter, nType)) continue;
        const std::string strLine = std::string(kit::eventName(nType)) + ' ' + szJson;   // 20261020 ZJH 一行：事件名 + 载荷原文
        kit::hostLog(p->pApi, QUARTZ_COMM_LOG_INFO, strLine);
        if (p->bToFile) appendFile(p, strLine);
    }
    p->file.close();   // 20261020 ZJH 停了：关文件（下一次起重新开）
}

// 20261020 ZJH 发动作的示范（能力要加 CONTROL、实例访问等级要选含控制的；做完宿主发 ActionDone 带同一个动作号与 userId）。
// 注意：别在「每个事件」里发动作——动作会引出新的事件（StateChanged、JobStarted、ActionDone…），就成了回环（评审 B-M12）；
// 在自己的触发条件上发（外部设备来了信号、收到某一类事件且满足条件），并且用 ActionDone 等上一个做完再发下一个：
//   void sendSingleJob(LoggerInst* p) {
//       unsigned int nActionId = 0;   char szErr[256] = {};
//       const std::string strAction = kit::JsonObjectWriter().str("action", "StartSingleJob").str("userId", "demo").text();
//       if (p->pApi->queueAction(p->pApi->pCtx, strAction.c_str(), &nActionId, szErr, static_cast<int>(sizeof(szErr))) != 0) kit::hostLog(p->pApi, QUARTZ_COMM_LOG_WARN, szErr);
//   }

// 20261020 ZJH 线程入口：异常不许跑出线程（跑出去 = std::terminate = 整个程序退出；宿主只接得住它调进插件的那几次）
void eventLoopGuarded(LoggerInst* p) {
    try {
        eventLoop(p);
    } catch (const std::exception& e) {
        kit::hostLog(p->pApi, QUARTZ_COMM_LOG_ERROR, std::string("事件线程异常退出：") + e.what());
    } catch (...) {
        kit::hostLog(p->pApi, QUARTZ_COMM_LOG_ERROR, "事件线程异常退出");
    }
}

// ===========================================================================
// 函数表（照抄）
// ===========================================================================
void* pluginCreate() { return new (std::nothrow) LoggerInst(); }
void pluginDestroy(void* h) { delete static_cast<LoggerInst*>(h); }

// 20261020 ZJH 起：拷配置、起事件线程、立即返回（要连外部设备的插件也在线程里连，不在这里等）
int startImpl(LoggerInst* p, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    std::string strErr;                       // 20261020 ZJH 读不出的原因
    if (!kit::parseInstanceConfig(szConfig, &p->cfg, &strErr)) {
        quartzCommCopyStr(pErr, nErrBytes, ("配置读不出：" + strErr).c_str());
        return 1;   // 20261020 ZJH 起不来
    }
    // 20261020 ZJH 【改这里】取参数（宿主已按声明收拾过：声明过的键都在、类型都对）
    p->strFilter = p->cfg.paramStr("events", "all");
    p->bToFile = p->cfg.paramBool("toFile");
    const std::string strDir = p->cfg.paramStr("dir");
    p->dir = strDir.empty() ? exeDir() / L"logs" / L"comm_events" : std::filesystem::path(widen(strDir));
    if (p->dir.is_relative()) p->dir = exeDir() / p->dir;   // 20261020 ZJH 相对路径按程序目录算（不按进程当前目录，评审 A-M7）
    p->bFileWarned = false;
    p->pApi = pApi;
    p->bStop = false;
    p->thr = std::thread(eventLoopGuarded, p);   // 20261020 ZJH 起不了会抛 std::system_error（外面一层接）
    return 0;   // 20261020 ZJH 起了
}

// 20261020 ZJH 函数表的 start：接住异常（C 边界上不许漏）
int pluginStart(void* h, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    auto* p = static_cast<LoggerInst*>(h);   // 20261020 ZJH 这个实例
    try {
        return startImpl(p, szConfig, pApi, pErr, nErrBytes);
    } catch (const std::exception& e) {
        quartzCommCopyStr(pErr, nErrBytes, (std::string("起不来：") + e.what()).c_str());
    } catch (...) {
        quartzCommCopyStr(pErr, nErrBytes, "起不来：插件内部出错");
    }
    p->pApi = nullptr;
    return 2;   // 20261020 ZJH 起不来
}

// 20261020 ZJH 停：置标志、join（宿主已先放了 Shutdown 事件，线程很快就退）
void pluginStop(void* h) {
    auto* p = static_cast<LoggerInst*>(h);
    p->bStop = true;
    if (p->thr.joinable()) p->thr.join();
    p->pApi = nullptr;   // 20261020 ZJH stop 返回之后不许再碰宿主表
}

const QuartzCommVTable g_vt = {
    sizeof(QuartzCommVTable), pluginName, pluginVersion, pluginDescription, pluginCapabilities, pluginParamSpecs, pluginValidate,
    pluginCreate, pluginDestroy, pluginStart, pluginStop,
};

}   // namespace

extern "C" {

QUARTZ_COMM_EXPORT unsigned int quartzCommAbiVersion(void) { return QUARTZ_COMM_ABI_VERSION; }
QUARTZ_COMM_EXPORT const QuartzCommVTable* quartzCommVTable(void) { return &g_vt; }

}   // extern "C"
