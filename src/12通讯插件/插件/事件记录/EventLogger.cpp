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

namespace kit = quartz::commkit;  // 20261031 ZJH 插件工具头的命名空间起个短别名

// ===========================================================================
// 【改这里】插件的名字、版本、说明、能力、参数声明、校验
// ===========================================================================
constexpr const char* kName = "eventlogger";   // 20261020 ZJH 插件名（配置里 plugin 键用；全小写、不带空格，别和别的插件重名）
constexpr const char* kVersion = "1.0.0";      // 20261020 ZJH 插件自己的版本（显示用）

const char* pluginName() { return kName; }     // 20261031 ZJH 函数表入口：返回插件名
const char* pluginVersion() { return kVersion; }  // 20261031 ZJH 函数表入口：返回插件版本
const char* pluginDescription() { return "事件记录（示例）：每个事件写进实例日志，可选按日写文件"; }   // 20261020 ZJH 一句话说明（添加菜单的悬停）
// 20261020 ZJH 能做什么：只收事件（要发动作就再或上 QUARTZ_COMM_ACCESS_CONTROL，并看下面事件循环里注释掉的示范）
unsigned int pluginCapabilities() { return QUARTZ_COMM_ACCESS_MONITOR; }

// 20261020 ZJH 参数声明（JSON 数组；页面按它生成编辑器、宿主按它收拾配置）：类别空的归「常规」，同类别的在一个可折叠组里
const char* pluginParamSpecs() {
    // 20261031 ZJH 返回参数声明的 JSON 数组（几段相邻原始字符串编译期拼成一份）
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
    // 20261031 ZJH 先把宿主给的配置文本解析出来
    if (!kit::parseInstanceConfig(szConfig, &cfg, &strErr)) {
        // 20261020 ZJH 宿主给的配置读不出（不该发生）：整体报错
        strJson = R"({"messages":[{"level":"error","text":)" + kit::jsonQuote("配置读不出：" + strErr) + "}]}";
    // 20261031 ZJH 下一个分支：配置里没开写文件，目录这一项没意义
    } else if (!cfg.paramBool("toFile")) {
        strJson = R"({"disabled":["dir"]})";   // 20261020 ZJH 不写文件：目录压灰
    } else {  // 20261031 ZJH 要写文件：目录可编辑，没有提示
        strJson = "{}";                        // 20261020 ZJH 没有要说的
    }
    return quartzCommPutStr(pOut, nOutBytes, strJson.c_str());  // 20261031 ZJH 按宿主给的缓冲写出结论，返回需要的字节数
}
// 20261031 ZJH 函数表的 validate：包一层接住异常
int pluginValidate(const char* szConfig, char* pOut, int nOutBytes) {
    try {  // 20261031 ZJH C 边界上不许漏异常
        return validateImpl(szConfig, pOut, nOutBytes);  // 20261031 ZJH 正常路径：交给真正的校验
    } catch (...) {  // 20261031 ZJH 任何异常都转成一条错误提示
        // 20261031 ZJH 回一条「插件内部出错」的错误消息，页面照常显示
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
    if (s.empty()) return std::wstring();  // 20261031 ZJH 空串直接返回空，免得调 API 拿到 0
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);   // 20261020 ZJH 要多少个宽字符
    std::wstring w(static_cast<size_t>(n > 0 ? n : 0), L'\0');  // 20261031 ZJH 按算出的长度预留宽字符缓冲，算失败就留空
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);     // 20261031 ZJH 第二次调用真正转换
    return w;  // 20261031 ZJH 返回宽字符结果
}

// 20261020 ZJH 宽字符 → UTF-8（路径写进日志）
std::string narrow(const std::wstring& w) {
    if (w.empty()) return std::string();  // 20261031 ZJH 空串直接返回空
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);   // 20261020 ZJH 要多少字节
    std::string s(static_cast<size_t>(n > 0 ? n : 0), '\0');  // 20261031 ZJH 按算出的字节数预留缓冲，算失败就留空
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);     // 20261031 ZJH 第二次调用真正转换
    return s;  // 20261031 ZJH 返回 UTF-8 结果
}

// 20261020 ZJH 程序目录（quartz.exe 所在）
std::filesystem::path exeDir() {
    wchar_t sz[MAX_PATH * 2] = {};   // 20261020 ZJH 路径
    const DWORD n = GetModuleFileNameW(nullptr, sz, static_cast<DWORD>(std::size(sz)));  // 20261031 ZJH 取当前进程 exe 的完整路径，n 是实际长度
    return std::filesystem::path(std::wstring(sz, n)).parent_path();                     // 20261031 ZJH 去掉文件名，只留目录
}

// 20261020 ZJH 实例名做文件名：Windows 不许的字符换成下划线
std::wstring fileSafe(const std::string& strName) {
    std::wstring w = widen(strName.empty() ? std::string("instance") : strName);  // 20261031 ZJH 实例名为空时用「instance」，转成宽字符
    for (wchar_t& c : w) {  // 20261031 ZJH 逐个字符检查
        if (c < 0x20 || wcschr(L"\\/:*?\"<>|", c)) c = L'_';                      // 20261031 ZJH 控制字符与 Windows 文件名禁用字符换成下划线
    }
    return w;               // 20261031 ZJH 返回可当文件名用的实例名
}

// 20261020 ZJH 本地时间：日期（文件名）与时刻（行首）
void localStamp(std::wstring* pDay, std::string* pTime) {
    SYSTEMTIME st = {};  // 20261031 ZJH 本地时间各字段
    GetLocalTime(&st);   // 20261031 ZJH 取本机本地时间（不是 UTC）
    wchar_t szDay[16] = {};  // 20261031 ZJH 日期串缓冲
    swprintf(szDay, std::size(szDay), L"%04u%02u%02u", static_cast<unsigned>(st.wYear), static_cast<unsigned>(st.wMonth), static_cast<unsigned>(st.wDay));  // 20261031 ZJH 日期格式成年月日 8 位
    char szTime[16] = {};    // 20261031 ZJH 时刻串缓冲
    // 20261031 ZJH 时刻格式成「时:分:秒.毫秒」
    snprintf(szTime, sizeof(szTime), "%02u:%02u:%02u.%03u", static_cast<unsigned>(st.wHour), static_cast<unsigned>(st.wMinute), static_cast<unsigned>(st.wSecond),
             static_cast<unsigned>(st.wMilliseconds));
    *pDay = szDay;           // 20261031 ZJH 写回日期
    *pTime = szTime;         // 20261031 ZJH 写回时刻
}

// 20261020 ZJH 追加一行到当天的文件（换了一天就换文件）；每行刷一次、失败当场发现、只报一次
void appendFile(LoggerInst* p, const std::string& strLine) {
    std::wstring strDay;    // 20261020 ZJH 年月日
    std::string strTime;    // 20261020 ZJH 时刻
    localStamp(&strDay, &strTime);  // 20261031 ZJH 取当前的日期与时刻
    const std::filesystem::path path = p->dir / (fileSafe(p->cfg.strName) + L"_" + strDay + L".log");   // 20261020 ZJH 当天的文件
    // 20261020 ZJH 没开着、或日子变了：换文件（二进制追加：UTF-8 原样、换行自己写）
    if (!p->file.is_open() || p->strFileDay != strDay) {
        p->file.close();      // 20261031 ZJH 先关掉旧文件（没开也无妨）
        p->file.clear();      // 20261031 ZJH 清掉流的错误位，好重新打开
        std::error_code ec;   // 20261020 ZJH 建目录的错（不抛）
        std::filesystem::create_directories(p->dir, ec);  // 20261031 ZJH 目录不在就建，失败不抛
        p->file.open(path, std::ios::app | std::ios::binary);  // 20261031 ZJH 以追加 + 二进制方式打开当天的文件
        p->strFileDay = strDay;  // 20261031 ZJH 记下这是哪一天的文件
    }
    if (p->file) {         // 20261031 ZJH 文件可写才写
        p->file << strTime << ' ' << strLine << "\r\n";  // 20261031 ZJH 一行：时刻、空格、内容，Windows 换行
        p->file.flush();   // 20261020 ZJH 每行刷：盘满、断电时少丢，失败在这里就能看到（不等关文件）
    }
    // 20261020 ZJH 写不进去（目录没权限、盘满）：实例日志里报一次、关掉文件（下一行再试开），之后照样记实例日志
    if (!p->file) {
        if (!p->bFileWarned) kit::hostLog(p->pApi, QUARTZ_COMM_LOG_WARN, "写不进日志文件：" + narrow(path.wstring()));  // 20261031 ZJH 只在第一次失败时报警告，免得刷屏
        p->bFileWarned = true;  // 20261031 ZJH 记下已经报过
        p->file.close();        // 20261031 ZJH 关掉坏掉的文件流
        p->file.clear();        // 20261031 ZJH 清错误位，下一行再试着开
    }
}

// 20261020 ZJH 【改这里】这一类事件记不记
bool wanted(const std::string& strFilter, int nType) {
    if (strFilter == "results") return nType == QUARTZ_COMM_EVENT_RESULT_READY;   // 20261020 ZJH 只记结果
    if (strFilter == "state") {   // 20261020 ZJH 状态、配方与错误
        // 20261031 ZJH 状态变化、配方准备 / 卸载、错误这几类才记
        return nType == QUARTZ_COMM_EVENT_STATE_CHANGED || nType == QUARTZ_COMM_EVENT_RECIPE_PREPARED || nType == QUARTZ_COMM_EVENT_RECIPE_UNPREPARED ||
               nType == QUARTZ_COMM_EVENT_ERROR;
    }
    return true;   // 20261020 ZJH 全部
}

// 20261020 ZJH 事件线程：等事件 → 处理；收到 Shutdown 或要停就退出
void eventLoop(LoggerInst* p) {
    kit::hostLog(p->pApi, QUARTZ_COMM_LOG_INFO, "开始记录事件");                     // 20261031 ZJH 实例日志里记一句开始了
    while (!p->bStop.load()) {                // 20261031 ZJH 没要停就一直等事件
        int nType = QUARTZ_COMM_EVENT_NONE;   // 20261020 ZJH 事件类型
        const char* szJson = p->pApi->waitEvent(p->pApi->pCtx, 100, &nType);   // 20261020 ZJH 最多等 100 ms（要停时最多晚这么久）
        if (!szJson) continue;                                  // 20261020 ZJH 超时：再等
        if (nType == QUARTZ_COMM_EVENT_SHUTDOWN) break;         // 20261020 ZJH 宿主要停了：收尾退出
        // 20261020 ZJH 【改这里】处理事件。szJson 只有效到下一次 waitEvent，要留就拷；不认识的类型与字段一律忽略
        if (!wanted(p->strFilter, nType)) continue;
        const std::string strLine = std::string(kit::eventName(nType)) + ' ' + szJson;   // 20261020 ZJH 一行：事件名 + 载荷原文
        kit::hostLog(p->pApi, QUARTZ_COMM_LOG_INFO, strLine);  // 20261031 ZJH 事件写进实例日志
        if (p->bToFile) appendFile(p, strLine);                // 20261031 ZJH 开了写文件就再追加到当天的文件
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
    try {  // 20261031 ZJH 线程入口外包一层，任何异常都不许跑出线程
        eventLoop(p);  // 20261031 ZJH 真正的事件循环
    } catch (const std::exception& e) {  // 20261031 ZJH 标准异常：把原因写进实例日志
        kit::hostLog(p->pApi, QUARTZ_COMM_LOG_ERROR, std::string("事件线程异常退出：") + e.what());  // 20261031 ZJH 记错误日志，带异常原因
    } catch (...) {    // 20261031 ZJH 其它异常：只记退出
        kit::hostLog(p->pApi, QUARTZ_COMM_LOG_ERROR, "事件线程异常退出");  // 20261031 ZJH 记错误日志
    }
}

// ===========================================================================
// 函数表（照抄）
// ===========================================================================
void* pluginCreate() { return new (std::nothrow) LoggerInst(); }
void pluginDestroy(void* h) { delete static_cast<LoggerInst*>(h); }  // 20261031 ZJH 函数表的 destroy：删掉实例

// 20261020 ZJH 起：拷配置、起事件线程、立即返回（要连外部设备的插件也在线程里连，不在这里等）
int startImpl(LoggerInst* p, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    std::string strErr;                       // 20261020 ZJH 读不出的原因
    // 20261031 ZJH 解析宿主给的配置，失败就报原因
    if (!kit::parseInstanceConfig(szConfig, &p->cfg, &strErr)) {
        quartzCommCopyStr(pErr, nErrBytes, ("配置读不出：" + strErr).c_str());  // 20261031 ZJH 把原因写进宿主给的错误缓冲
        return 1;   // 20261020 ZJH 起不来
    }
    // 20261020 ZJH 【改这里】取参数（宿主已按声明收拾过：声明过的键都在、类型都对）
    p->strFilter = p->cfg.paramStr("events", "all");
    p->bToFile = p->cfg.paramBool("toFile");                // 20261031 ZJH 写不写文件
    const std::string strDir = p->cfg.paramStr("dir");      // 20261031 ZJH 用户填的目录（可空）
    // 20261031 ZJH 空目录用程序目录下的 logs/comm_events，否则用用户填的
    p->dir = strDir.empty() ? exeDir() / L"logs" / L"comm_events" : std::filesystem::path(widen(strDir));
    if (p->dir.is_relative()) p->dir = exeDir() / p->dir;   // 20261020 ZJH 相对路径按程序目录算（不按进程当前目录，评审 A-M7）
    p->bFileWarned = false;                      // 20261031 ZJH 新的一次起，写文件失败要重新报
    p->pApi = pApi;  // 20261031 ZJH 记下宿主表，线程里要用
    p->bStop = false;  // 20261031 ZJH 清掉上次的停止标志
    p->thr = std::thread(eventLoopGuarded, p);   // 20261020 ZJH 起不了会抛 std::system_error（外面一层接）
    return 0;   // 20261020 ZJH 起了
}

// 20261020 ZJH 函数表的 start：接住异常（C 边界上不许漏）
int pluginStart(void* h, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    auto* p = static_cast<LoggerInst*>(h);   // 20261020 ZJH 这个实例
    try {  // 20261031 ZJH C 边界上不许漏异常
        return startImpl(p, szConfig, pApi, pErr, nErrBytes);  // 20261031 ZJH 正常路径：起成功返回 0、配置坏返回 1
    } catch (const std::exception& e) {                        // 20261031 ZJH 标准异常：原因写进错误缓冲
        quartzCommCopyStr(pErr, nErrBytes, (std::string("起不来：") + e.what()).c_str());  // 20261031 ZJH 返回给宿主的错误文字带异常原因
    } catch (...) {  // 20261031 ZJH 其它异常
        quartzCommCopyStr(pErr, nErrBytes, "起不来：插件内部出错");  // 20261031 ZJH 返回给宿主一句通用的错误
    }
    p->pApi = nullptr;  // 20261031 ZJH 起失败：不留宿主表
    return 2;   // 20261020 ZJH 起不来
}

// 20261020 ZJH 停：置标志、join（宿主已先放了 Shutdown 事件，线程很快就退）
void pluginStop(void* h) {
    auto* p = static_cast<LoggerInst*>(h);  // 20261031 ZJH 这个实例
    p->bStop = true;                        // 20261031 ZJH 通知事件线程退出
    if (p->thr.joinable()) p->thr.join();   // 20261031 ZJH 等线程退完才返回
    p->pApi = nullptr;   // 20261020 ZJH stop 返回之后不许再碰宿主表
}

// 20261031 ZJH 导出给宿主的函数表：头一个字段是表大小，宿主据此判断有哪些字段
const QuartzCommVTable g_vt = {
    sizeof(QuartzCommVTable), pluginName, pluginVersion, pluginDescription, pluginCapabilities, pluginParamSpecs, pluginValidate,
    pluginCreate, pluginDestroy, pluginStart, pluginStop,
};

}   // namespace

extern "C" {  // 20261031 ZJH 下面两个是 C 链接的导出符号，宿主按名字找

QUARTZ_COMM_EXPORT unsigned int quartzCommAbiVersion(void) { return QUARTZ_COMM_ABI_VERSION; }  // 20261031 ZJH 返回插件编译时的 ABI 版本，宿主据此判断能不能加载
QUARTZ_COMM_EXPORT const QuartzCommVTable* quartzCommVTable(void) { return &g_vt; }             // 20261031 ZJH 返回本插件的函数表

}   // extern "C"
