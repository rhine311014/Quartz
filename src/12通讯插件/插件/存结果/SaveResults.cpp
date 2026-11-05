// 20261020 ZJH Q15f-P3（设计 docs/superpowers/specs/2026-10-20-quartz-q15f-save-results-design.md R2–R5，取舍 F-c…F-p）：出厂通讯插件「存结果」。
// 只要监视：每条结果写一行 CSV（照 MERLIC save-results 的参数、表头与行；纯逻辑在 SaveResultsCsv.h）。不链 Qt，一个插件线程等事件（不用网络）。
// 文件跟着结果里的配方号走：配方号变了 / 卸载配方 / 离开就绪与运行（停机、出错、复位）/ 停实例时关；表头在第一条结果到时写，值名单变了另开带 -2 的文件；
// 按日格式跨零点换文件；「配方号」格式只在新的准备期清空重写，准备期里关了再开接着写（评审 A-S1 / B-S1）；
// 每行交给系统、约每秒提交到盘一次（取舍 F-e）；写不了时节流、计数，恢复时报漏了几条；新文件开头写 UTF-8 BOM（中文列名在 Excel 里才不乱码，取舍 F-h）
#include "SaveResultsCsv.h"

#include <windows.h>   // 20261020 ZJH 环境变量、本地时间、UTF-8 ↔ 宽字符、GetTickCount64
#include <io.h>        // 20261020 ZJH _commit / _fileno（把系统缓存里的数据提交到盘）
#include <share.h>     // 20261020 ZJH _wfsopen 的共享方式（_SH_DENYNO / _SH_DENYWR）

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <new>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace {   // 20261020 ZJH 本文件私有（只导出 CommAbi.h 的两个符号）

namespace kit = quartz::commkit;      // 20261020 ZJH 插件工具头
namespace sr = quartz::saveresults;   // 20261020 ZJH 存结果的纯逻辑

constexpr const char* kName = "saveresults";   // 20261020 ZJH 插件名
constexpr const char* kVersion = "1.0.0";      // 20261020 ZJH 插件版本
constexpr int kWaitMs = 100;                   // 20261020 ZJH 一次最多等多久的事件（没有网络：直接阻塞等）
constexpr int kMaxSuffixTries = 100;           // 20261020 ZJH 开文件时最多试几个后缀（同一配方表头变了 / 被占用这么多次就不写了）
constexpr unsigned long long kCommitMs = 1000;       // 20261020 ZJH 评审 A-I2 / B-I5：最多隔这么久把系统缓存提交到盘一次（断电最多丢这么久）
constexpr unsigned long long kRetryAfterWriteFailMs = 5000;   // 20261020 ZJH 评审 A-I1：写失败后歇这么久再开（不每条结果建一个空文件、不刷屏）
constexpr unsigned long long kDrainMs = 500;         // 20261020 ZJH 评审 A-M11：叫停之后最多花这么久把排着的结果写完

// 20261020 ZJH 一个实例
struct SaveInst {
    const QuartzCommHostApi* pApi = nullptr;   // 20261020 ZJH 宿主表（start 到 stop 返回之间有效）
    kit::InstanceConfig      cfg;              // 20261020 ZJH 这一次起的配置
    sr::Settings             set;              // 20261020 ZJH 设置
    std::filesystem::path    dir;              // 20261020 ZJH 展开后的目录
    std::FILE*               pFile = nullptr;  // 20261020 ZJH 开着的文件（没有 = nullptr）
    std::string              strFile;          // 20261020 ZJH 开着的文件路径（UTF-8，日志用）
    sr::OpenState            cur;              // 20261020 ZJH 开着的文件的配方号、日期、表头、后缀
    std::vector<std::wstring> vecTruncated;    // 20261020 ZJH 「配方号」格式：这个准备期里已经清空过的文件（再开接着写，评审 A-S1 / B-S1）
    long long                nDropped = 0;     // 20261020 ZJH 评审 A-I1 / A-M9：上次写成之后没写进文件的结果条数
    bool                     bFailWarned = false;   // 20261020 ZJH 写不了已经报过（不刷屏；恢复时报条数）
    unsigned long long       nRetryAtTick = 0;      // 20261020 ZJH 写失败后到这个时刻（GetTickCount64）之前不再试（0 = 不歇）
    unsigned long long       nLastCommitTick = 0;   // 20261020 ZJH 上次提交到盘的时刻
    bool                     bDirty = false;        // 20261020 ZJH 有交给了系统、还没提交到盘的行
    std::thread              thr;              // 20261020 ZJH 插件线程
    std::atomic<bool>        bStop{false};     // 20261020 ZJH 要停
};

// 20261020 ZJH 记一条信息 / 警告日志（宿主表转给通讯页的实例日志）
void logInfo(SaveInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_INFO, s); }
void logWarn(SaveInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_WARN, s); }  // 20261031 ZJH 警告级日志，进实例日志

// 20261020 ZJH 单调时钟毫秒（节流与提交间隔用；不受改系统时间影响）
unsigned long long tickMs() { return GetTickCount64(); }

// 20261020 ZJH UTF-8 → 宽字符（Windows 的文件路径与环境变量名）
std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();   // 20261020 ZJH 空串：直接空
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);   // 20261020 ZJH 先问要几个宽字符
    std::wstring w(static_cast<std::size_t>(n > 0 ? n : 0), L'\0');   // 20261020 ZJH 按需分配
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);   // 20261020 ZJH 再真转
    return w;   // 20261020 ZJH 交回（转不了 = 空）
}
// 20261020 ZJH 宽字符 → UTF-8（日志与环境变量的值）
std::string narrow(const std::wstring& w) {
    if (w.empty()) return std::string();   // 20261020 ZJH 空串：直接空
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);   // 20261020 ZJH 先问要几个字节
    std::string s(static_cast<std::size_t>(n > 0 ? n : 0), '\0');   // 20261020 ZJH 按需分配
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);   // 20261020 ZJH 再真转
    return s;   // 20261020 ZJH 交回
}

// 20261020 ZJH 环境变量（UTF-8；用户名有中文时路径里也有）
std::string envLookup(const std::string& strName, bool* pFound) {
    const std::wstring wName = widen(strName);   // 20261020 ZJH 宽字符名
    const DWORD n = GetEnvironmentVariableW(wName.c_str(), nullptr, 0);   // 20261020 ZJH 要多大（含结尾 0；没有 = 0）
    *pFound = n > 0;   // 20261020 ZJH 有没有这个变量
    if (n == 0) return std::string();   // 20261020 ZJH 没有：空
    std::wstring w(static_cast<std::size_t>(n), L'\0');   // 20261020 ZJH 按需分配
    const DWORD nGot = GetEnvironmentVariableW(wName.c_str(), w.data(), n);   // 20261020 ZJH 真取（返回不含结尾 0 的长度）
    w.resize(nGot < n ? nGot : 0);   // 20261020 ZJH 去掉结尾 0（两次之间被改大了 = 取不到，按空）
    return narrow(w);   // 20261020 ZJH 交回 UTF-8
}

// 20261020 ZJH 此刻的 UTC 毫秒（时间格式的文件名用）
long long utcNowMs() {
    FILETIME ft = {};   // 20261020 ZJH 系统时间（UTC，1601 年起的 100 ns）
    GetSystemTimeAsFileTime(&ft);  // 20261031 ZJH 取系统的 UTC 时间
    const unsigned long long n100 = (static_cast<unsigned long long>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;   // 20261020 ZJH 拼成 64 位
    return static_cast<long long>(n100 / 10000ULL) - 11644473600000LL;   // 20261020 ZJH 换到 1970 年起的毫秒
}
// 20261020 ZJH 此刻的本地日期 yyyyMMdd（按日格式的文件名用）
std::string localDate() {
    SYSTEMTIME st = {};   // 20261020 ZJH 本地时间
    GetLocalTime(&st);  // 20261031 ZJH 取本机本地时间
    char sz[16] = {};   // 20261020 ZJH 8 位够用
    std::snprintf(sz, sizeof(sz), "%04u%02u%02u", static_cast<unsigned>(st.wYear), static_cast<unsigned>(st.wMonth), static_cast<unsigned>(st.wDay));  // 20261031 ZJH 格式成年月日 8 位
    return sz;   // 20261020 ZJH 交回
}

// 20261020 ZJH 这条结果没写进文件：计数；第一次报一条（之后不刷屏，恢复时报一共漏了几条）
void dropResult(SaveInst* p, const std::string& strWhy) {
    ++p->nDropped;   // 20261020 ZJH 计数
    if (p->bFailWarned) return;   // 20261020 ZJH 报过了
    p->bFailWarned = true;        // 20261020 ZJH 记下报过
    logWarn(p, strWhy + "（之后的结果先不写，恢复时报漏了几条）");  // 20261031 ZJH 只在第一次报：带原因，说明之后先不写
}

// 20261020 ZJH 把交给系统的行提交到盘（bForce = 不看间隔）
void commitFile(SaveInst* p, bool bForce) {
    if (!p->pFile || !p->bDirty) return;   // 20261020 ZJH 没开着 / 没有没提交的
    const unsigned long long nNow = tickMs();   // 20261020 ZJH 此刻
    if (!bForce && nNow - p->nLastCommitTick < kCommitMs) return;   // 20261020 ZJH 不到一秒：攒着（每件一次 FlushFileBuffers 在机械盘 / 网络盘上太贵）
    _commit(_fileno(p->pFile));   // 20261020 ZJH 系统缓存 → 盘（fflush 只到系统缓存，断电会丢）
    p->nLastCommitTick = nNow;    // 20261020 ZJH 记下
    p->bDirty = false;            // 20261020 ZJH 都提交了
}

// 20261020 ZJH 关开着的文件（没开着什么都不做）
void closeFile(SaveInst* p, const char* szWhy) {
    if (!p->pFile) return;   // 20261020 ZJH 没开着
    // 20261020 ZJH 评审 A-M6：先把指针与状态清掉、再关、最后记日志——记日志抛异常也不会留下关过的 FILE*（再用 / 再关会让进程崩）
    std::FILE* f = p->pFile;                  // 20261020 ZJH 要关的
    const std::string strPath = p->strFile;   // 20261020 ZJH 日志用
    const bool bDirty = p->bDirty;            // 20261020 ZJH 有没有没提交的
    p->pFile = nullptr;           // 20261020 ZJH 清状态：下一条结果重新开
    p->strFile.clear();           // 20261031 ZJH 清路径
    p->cur = sr::OpenState();     // 20261031 ZJH 清开着的文件的状态
    p->bDirty = false;                   // 20261031 ZJH 状态里不再有未提交的行
    std::fflush(f);                      // 20261020 ZJH CRT 缓冲 → 系统
    if (bDirty) _commit(_fileno(f));     // 20261020 ZJH 系统 → 盘（关文件是交出去的时刻：一定提交）
    std::fclose(f);                      // 20261020 ZJH 关
    logInfo(p, std::string("关文件（") + szWhy + "）：" + strPath);   // 20261020 ZJH 记一笔为什么关
}

// 20261020 ZJH 读一个文件的第一行（去掉 UTF-8 BOM 与行结束符；读不了 = 空）
std::string firstLine(const std::filesystem::path& path) {
    std::FILE* f = _wfsopen(path.c_str(), L"rb", _SH_DENYNO);   // 20261020 ZJH 宽字符路径打开（中文目录）；不挡别人读写
    if (!f) return std::string();   // 20261020 ZJH 读不了：空（调用方当表头对不上）
    std::string s;   // 20261020 ZJH 读到的
    char sz[4096];   // 20261020 ZJH 一次读一段
    while (std::fgets(sz, static_cast<int>(sizeof(sz)), f)) {   // 20261020 ZJH 表头可能比一段长：读到换行为止
        s += sz;     // 20261031 ZJH 接上这一段
        if (!s.empty() && s.back() == '\n') break;   // 20261020 ZJH 读到第一行末尾
    }
    std::fclose(f);  // 20261031 ZJH 读完就关，不占着文件
    if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) s.erase(0, 3);   // 20261020 ZJH 去 BOM（取舍 F-h）
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();   // 20261020 ZJH 去行结束符
    return s;   // 20261020 ZJH 交回
}

// 20261020 ZJH 评审 A-M8：文件最后一个字节是不是换行（接着写之前看上一行写没写完；读不了当是）
bool endsWithNewline(const std::filesystem::path& path) {
    std::FILE* f = _wfsopen(path.c_str(), L"rb", _SH_DENYNO);   // 20261020 ZJH 只读
    if (!f) return true;   // 20261020 ZJH 读不了：不补（开写时自会失败）
    bool bNewline = true;   // 20261020 ZJH 缺省当是
    if (_fseeki64(f, -1, SEEK_END) == 0) bNewline = std::fgetc(f) == '\n';   // 20261020 ZJH 读最后一个字节
    std::fclose(f);    // 20261031 ZJH 读完就关
    return bNewline;   // 20261020 ZJH 交回
}

// 20261020 ZJH 为这条结果开文件（配方号 nRecipe、值名单 vecNames、后缀从 nSuffix 起）：
// 时间格式撞上已有的换后缀（取舍 F-i）；按日格式、「配方号」格式在准备期里再开都接着写，表头不同换后缀；「配方号」格式准备期里第一次开清空重写（同 MERLIC）；
// 被别的程序占着（共享冲突）换后缀另开（评审 A-M9）
bool openFile(SaveInst* p, long long nRecipe, const std::vector<std::string>& vecNames, int nSuffix) {
    std::error_code ec;   // 20261020 ZJH 文件系统的错误（不抛）
    std::filesystem::create_directories(p->dir, ec);   // 20261020 ZJH 目录不存在就建（建不了下面开文件时报）
    const std::string strHeader = sr::headerLine(p->set, vecNames);   // 20261020 ZJH 这份文件的表头
    const long long nNow = utcNowMs();          // 20261020 ZJH 开文件那一刻（时间格式的名字）
    const std::string strDate = localDate();    // 20261020 ZJH 今天（按日格式的名字）
    const sr::FileName eFmt = p->set.eFileName;   // 20261020 ZJH 文件名格式
    int k = nSuffix;   // 20261020 ZJH 这次试的后缀
    for (int nTry = 0; nTry < kMaxSuffixTries; ++nTry, k = sr::nextSuffix(k)) {   // 20261020 ZJH 逐个后缀试
        const std::filesystem::path path = p->dir / std::filesystem::path(widen(sr::fileNameOf(p->set, nRecipe, nNow, strDate, k)));   // 20261020 ZJH 这个后缀的全路径
        // 20261020 ZJH 时间格式按秒起名：同一秒里关了又开（停机马上再跑）会撞上刚写的那个——加后缀，别清空它（取舍 F-i）
        if (eFmt == sr::FileName::TimeAndRecipe && std::filesystem::exists(path, ec)) continue;
        const bool bTruncatedBefore = std::find(p->vecTruncated.begin(), p->vecTruncated.end(), path.wstring()) != p->vecTruncated.end();   // 20261020 ZJH 这个准备期里清空过
        const bool bAppend = eFmt == sr::FileName::DateAndRecipe || (eFmt == sr::FileName::Recipe && bTruncatedBefore);   // 20261020 ZJH 接着写
        bool bHasContent = false;   // 20261020 ZJH 已有内容（接着写时）
        bool bNeedNewline = false;  // 20261020 ZJH 上一行没写完（要先补换行）
        if (bAppend && std::filesystem::exists(path, ec) && std::filesystem::file_size(path, ec) > 0) {   // 20261020 ZJH 接着写一个已有的
            if (firstLine(path) != strHeader) continue;   // 20261020 ZJH 表头不同：换下一个后缀（一个文件只一种表头，取舍 F-d）
            bHasContent = true;                           // 20261020 ZJH 同表头：不重写表头
            bNeedNewline = !endsWithNewline(path);        // 20261020 ZJH 评审 A-M8：上次最后一行写到一半（磁盘满 / 进程被杀）
        }
        // 20261020 ZJH 二进制开（行结束符自己写 \r\n）。共享方式：允许别人同时读（现场边跑边拿去看），挡别人写（取舍 F-k）；
        // 不用 _wfopen_s——它开的文件不许任何共享，写着的时候别人连读都读不了
        std::FILE* f = _wfsopen(path.c_str(), bAppend ? L"ab" : L"wb", _SH_DENYWR);
        if (!f) {   // 20261020 ZJH 开不了
            unsigned long nDos = 0;   // 20261020 ZJH 系统错误码
            _get_doserrno(&nDos);     // 20261031 ZJH 取开文件失败的系统错误码
            if (nDos == ERROR_SHARING_VIOLATION || nDos == ERROR_LOCK_VIOLATION) {   // 20261020 ZJH 评审 A-M9：被别的程序占着（Excel 打开着）：另开下一个后缀
                logInfo(p, "文件被别的程序占着，改写下一个文件名：" + narrow(path.wstring()));          // 20261031 ZJH 记一条信息日志，接着试下一个后缀
                continue;
            }
            dropResult(p, "开不了文件：" + narrow(path.wstring()));   // 20261020 ZJH 没权限、目录建不了：这条不写，下一条再试
            return false;     // 20261031 ZJH 这条结果不写，返回开失败
        }
        if (eFmt == sr::FileName::Recipe && !bAppend) p->vecTruncated.push_back(path.wstring());   // 20261020 ZJH 这个准备期里清空过它了：之后再开接着写
        if (bNeedNewline) {   // 20261020 ZJH 半行自成一行，不污染下一行
            std::fwrite("\r\n", 1, 2, f);  // 20261031 ZJH 先补一个换行，让半行自成一行
            logWarn(p, "上次最后一行没写完（磁盘满或进程被杀）：补了换行，那半行自成一行：" + narrow(path.wstring()));              // 20261031 ZJH 报警告说明补过换行
        }
        if (!bHasContent) {   // 20261020 ZJH 新文件（或清空重写）：BOM + 表头
            const std::string strHead = "\xEF\xBB\xBF" + strHeader + "\r\n";   // 20261020 ZJH UTF-8 BOM（取舍 F-h）
            std::fwrite(strHead.data(), 1, strHead.size(), f);   // 20261020 ZJH 写表头（写不进的话下面写行时会发现）
        }
        std::fflush(f);   // 20261020 ZJH 表头交给系统
        p->pFile = f;   // 20261020 ZJH 记下开着的文件
        p->strFile = narrow(path.wstring());   // 20261020 ZJH 路径（日志用）
        p->cur.bOpen = true;          // 20261020 ZJH 开着
        p->cur.nRecipe = nRecipe;     // 20261020 ZJH 哪个配方的
        p->cur.vecNames = vecNames;   // 20261020 ZJH 哪份表头
        p->cur.strDate = strDate;     // 20261020 ZJH 哪一天
        p->cur.nSuffix = k;           // 20261020 ZJH 第几个后缀
        p->bDirty = true;             // 20261020 ZJH 表头还没提交到盘
        logInfo(p, std::string(bHasContent ? "接着写：" : "开文件：") + p->strFile);   // 20261020 ZJH 记一笔
        return true;   // 20261020 ZJH 开成了
    }
    dropResult(p, "这个配方的文件名后缀试了 100 个都不能用（表头变了太多次或都被占着）");   // 20261020 ZJH 极端情况
    return false;   // 20261020 ZJH 开不了
}

// 20261020 ZJH 一条结果：该换文件就换，写一行
void writeResult(SaveInst* p, const kit::JsonValue& rec) {
    if (p->nRetryAtTick != 0) {   // 20261020 ZJH 评审 A-I1：刚写失败过
        if (tickMs() < p->nRetryAtTick) { dropResult(p, "写失败后暂停"); return; }   // 20261020 ZJH 还在歇：这条不写（计数）
        p->nRetryAtTick = 0;   // 20261020 ZJH 歇够了：再试
    }
    const long long nRecipe = rec["recipeNo"].toInt(0);   // 20261020 ZJH 这条的配方号（0 = 方案不在方案库）
    const std::vector<std::string> vecNames = sr::valueNames(rec);   // 20261020 ZJH 这条的值名单
    const sr::FileDecision d = sr::decideFile(p->set, p->cur, nRecipe, localDate(), vecNames);   // 20261020 ZJH 要不要换文件（纯逻辑）
    if (d.szCloseWhy) closeFile(p, d.szCloseWhy);   // 20261020 ZJH 换：关旧的
    if (!p->pFile && !openFile(p, nRecipe, vecNames, d.nNextSuffix)) return;   // 20261020 ZJH 没开着就开；开不了这条不写（openFile 已计数）
    const std::string strLine = sr::rowLine(p->set, rec) + "\r\n";   // 20261020 ZJH 一行
    // 20261020 ZJH 每行交给系统（进程被杀不丢）；写不进（磁盘满、网络盘掉线）关掉、歇 5 s 再开
    if (std::fwrite(strLine.data(), 1, strLine.size(), p->pFile) != strLine.size() || std::fflush(p->pFile) != 0) {
        const std::string strPath = p->strFile;   // 20261020 ZJH 日志用（关了就清了）
        closeFile(p, "写失败");                      // 20261031 ZJH 关掉写坏的文件（指针与状态一并清掉）
        p->nRetryAtTick = tickMs() + kRetryAfterWriteFailMs;   // 20261020 ZJH 歇一会儿
        dropResult(p, "写不进文件（磁盘满了？网络目录掉线？）：" + strPath);       // 20261031 ZJH 计入漏写并报一次原因
        return;         // 20261031 ZJH 这条不写了
    }
    p->bDirty = true;   // 20261020 ZJH 有没提交到盘的
    if (p->nDropped > 0) logWarn(p, "恢复写文件：之前有 " + std::to_string(p->nDropped) + " 条结果没写进文件");   // 20261020 ZJH 恢复：报漏了几条
    p->nDropped = 0;          // 20261020 ZJH 清计数
    p->bFailWarned = false;   // 20261020 ZJH 之后再写不了要重新报
    commitFile(p, false);     // 20261020 ZJH 隔够一秒就提交到盘（取舍 F-e）
}

// 20261020 ZJH 处理一个事件；返回假 = Shutdown
bool handleEvent(SaveInst* p, int nType, const char* szJson) {
    if (nType == QUARTZ_COMM_EVENT_SHUTDOWN) return false;   // 20261020 ZJH 宿主要退出：收尾
    kit::JsonValue ev;   // 20261020 ZJH 载荷
    if (!kit::parseJson(szJson, &ev) || !ev.isObject()) return true;   // 20261020 ZJH 读不出：跳过（宿主不会发）
    if (ev["dropped"].toInt(0) > 0) logWarn(p, "事件队列满丢了 " + std::to_string(ev["dropped"].toInt(0)) + " 个事件：可能有结果没写进文件");   // 20261020 ZJH 宿主提示丢过
    if (nType == QUARTZ_COMM_EVENT_RESULT_READY) {   // 20261020 ZJH 一条结果：写一行
        writeResult(p, ev);  // 20261031 ZJH 写一行进 CSV
        return true;         // 20261031 ZJH 继续等下一个事件
    }
    if (sr::startsPreparePeriod(nType)) p->vecTruncated.clear();   // 20261020 ZJH 新的准备期：「配方号」格式下一次开文件清空重写（同 MERLIC）
    if (const char* szWhy = sr::closeReasonOfEvent(nType, ev, p->cur.nRecipe)) closeFile(p, szWhy);   // 20261020 ZJH 该关就关（纯逻辑判断）
    return true;   // 20261020 ZJH 接着等下一个
}

// 20261020 ZJH 插件线程：等事件、处理；叫停之后在预算内把排着的结果写完（评审 A-M11），停的时候关文件
void runLoop(SaveInst* p) {
    logInfo(p, "结果写到目录：" + narrow(p->dir.wstring()));   // 20261020 ZJH 起来时报一次目录（现场找文件用）
    unsigned long long nStopTick = 0;   // 20261020 ZJH 看到叫停的时刻（0 = 还没叫停）
    for (;;) {   // 20261020 ZJH 直到 Shutdown、或叫停后队列空了 / 预算用完
        const bool bStopping = p->bStop.load();   // 20261020 ZJH 宿主调了 stop（它先推了 Shutdown，排在前面的结果还在队列里）
        if (bStopping && nStopTick == 0) nStopTick = tickMs();   // 20261020 ZJH 记下叫停的时刻
        if (bStopping && tickMs() - nStopTick > kDrainMs) break;   // 20261020 ZJH 收尾预算用完：不等了
        int nType = QUARTZ_COMM_EVENT_NONE;   // 20261020 ZJH 事件类型
        const char* szJson = p->pApi->waitEvent(p->pApi->pCtx, bStopping ? 0 : kWaitMs, &nType);   // 20261020 ZJH 平时最多等 100 ms；叫停后只取不等
        if (!szJson) {   // 20261020 ZJH 没有事件
            if (bStopping) break;   // 20261020 ZJH 叫停了、队列空了：收尾
            commitFile(p, false);   // 20261020 ZJH 闲着：隔够一秒把没提交的提交到盘（最后一件之后不会一直挂在缓存里）
            continue;
        }
        bool bGoOn = true;   // 20261020 ZJH 没收到 Shutdown
        try {   // 20261020 ZJH 一个事件出异常记日志、接着处理下一个
            bGoOn = handleEvent(p, nType, szJson);  // 20261031 ZJH 处理这个事件，返回假表示收到 Shutdown
        } catch (const std::exception& e) {         // 20261031 ZJH 标准异常：记一笔，不中断循环
            logWarn(p, std::string("处理事件时出错：") + e.what());  // 20261031 ZJH 带上异常原因记警告
        }
        if (!bGoOn) break;   // 20261020 ZJH Shutdown：收尾
    }
    if (p->nDropped > 0) logWarn(p, "停实例：之前有 " + std::to_string(p->nDropped) + " 条结果没写进文件");   // 20261020 ZJH 最后报一次漏了几条
    closeFile(p, "停实例");   // 20261020 ZJH 停了：关文件（提交到盘）
}

// 20261020 ZJH 线程入口：接住一切异常（不许逃出线程函数，否则 std::terminate 带走整个 Quartz）
void runGuarded(SaveInst* p) {
    try {  // 20261031 ZJH 线程函数里的一切异常都在这里接住
        runLoop(p);                // 20261031 ZJH 正常的事件循环
    } catch (...) {   // 20261020 ZJH 兜底：先清指针再关（评审 A-M6），再记一笔
        std::FILE* f = p->pFile;   // 20261020 ZJH 要关的
        p->pFile = nullptr;        // 20261031 ZJH 先清指针，防二次关闭
        if (f) std::fclose(f);     // 20261031 ZJH 再关文件
        try {                      // 20261031 ZJH 记日志本身也可能抛，再包一层
            kit::hostLog(p->pApi, QUARTZ_COMM_LOG_ERROR, "插件线程异常退出");  // 20261031 ZJH 记一条错误日志
        } catch (...) {   // 20261020 ZJH 记日志也不成：算了
        }
    }
}

// ===========================================================================
// 20261020 ZJH 函数表（入口一律接住异常）
// ===========================================================================
const char* pluginName() { return kName; }         // 20261020 ZJH 插件名
const char* pluginVersion() { return kVersion; }   // 20261020 ZJH 插件版本
const char* pluginDescription() { return "存结果：每条结果写一行 CSV（照 MERLIC save-results 的表头与行；可加测量号 / 零件号 / 计时）"; }   // 20261020 ZJH 通讯页显示
unsigned int pluginCapabilities() { return QUARTZ_COMM_ACCESS_MONITOR; }   // 20261020 ZJH 只要监视
const char* pluginParamSpecs() { return sr::paramSpecsJson(); }            // 20261020 ZJH 参数声明

// 20261020 ZJH 校验参数（通讯页每次改参数都调；不碰磁盘）
int pluginValidate(const char* szConfig, char* pOut, int nOutBytes) {
    try {  // 20261031 ZJH C 边界上不许漏异常
        kit::InstanceConfig cfg;   // 20261020 ZJH 配置
        std::string strErr;        // 20261020 ZJH 读不出的原因
        if (!kit::parseInstanceConfig(szConfig, &cfg, &strErr)) {   // 20261020 ZJH 宿主给的配置读不出（不该有）
            // 20261031 ZJH 拼一条错误消息，带配置读不出的原因
            const std::string s = R"({"messages":[{"level":"error","text":)" + kit::jsonQuote("配置读不出：" + strErr) + "}]}";
            return quartzCommPutStr(pOut, nOutBytes, s.c_str());    // 20261031 ZJH 按宿主给的缓冲写出，返回需要的字节数
        }
        return quartzCommPutStr(pOut, nOutBytes, sr::validateJson(cfg, envLookup).c_str());   // 20261020 ZJH 纯逻辑校验
    } catch (...) {   // 20261020 ZJH 兜底
        // 20261031 ZJH 回一条「插件内部出错」的错误消息
        return quartzCommPutStr(pOut, nOutBytes, R"({"messages":[{"level":"error","text":"校验时插件内部出错"}]})");
    }
}

void* pluginCreate() { return new (std::nothrow) SaveInst(); }    // 20261020 ZJH 建实例（分配失败返回空，宿主报错）
void pluginDestroy(void* h) { delete static_cast<SaveInst*>(h); }  // 20261020 ZJH 删实例（宿主保证先 stop）

// 20261020 ZJH 起实例：读配置、展开目录、起线程（不碰磁盘：目录在第一条结果到时才建）
int startImpl(SaveInst* p, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    if (p->thr.joinable()) p->thr.join();   // 20261020 ZJH 线程自己退了、宿主没调 stop 又起：先收掉
    std::string strErr;   // 20261020 ZJH 读不出的原因
    if (!kit::parseInstanceConfig(szConfig, &p->cfg, &strErr)) {   // 20261020 ZJH 配置读不出
        quartzCommCopyStr(pErr, nErrBytes, ("配置读不出：" + strErr).c_str());  // 20261031 ZJH 把原因写进宿主给的错误缓冲
        return 1;   // 20261020 ZJH 起不来
    }
    p->set = sr::settingsOf(p->cfg);   // 20261020 ZJH 设置
    std::string strDir;   // 20261020 ZJH 展开后的目录
    const std::string strProblem = sr::directoryProblem(p->set.strDirectory, envLookup, &strDir);   // 20261020 ZJH 评审 A-M7：同校验的判据
    if (!strProblem.empty()) {   // 20261020 ZJH 目录不行：起不来（校验已经标红）
        quartzCommCopyStr(pErr, nErrBytes, strProblem.c_str());  // 20261031 ZJH 把目录的问题写进错误缓冲
        return 2;   // 20261020 ZJH 起不来
    }
    p->dir = std::filesystem::path(widen(strDir));   // 20261020 ZJH 宽字符路径（中文目录）
    p->pApi = pApi;               // 20261020 ZJH 宿主表
    p->pFile = nullptr;           // 20261020 ZJH 还没开文件
    p->strFile.clear();           // 20261031 ZJH 还没开文件，路径清空
    p->cur = sr::OpenState();     // 20261020 ZJH 没有开着的
    p->vecTruncated.clear();      // 20261020 ZJH 起实例 = 新的准备期（「配方号」格式下一次开清空重写，同 MERLIC）
    p->nDropped = 0;              // 20261020 ZJH 没漏
    p->bFailWarned = false;       // 20261020 ZJH 没报过
    p->nRetryAtTick = 0;          // 20261020 ZJH 不歇
    p->nLastCommitTick = 0;       // 20261020 ZJH 没提交过
    p->bDirty = false;            // 20261020 ZJH 没有没提交的
    p->bStop = false;             // 20261020 ZJH 不停
    p->thr = std::thread(runGuarded, p);   // 20261020 ZJH 起不了会抛 std::system_error（外面一层接）
    return 0;   // 20261020 ZJH 起来了
}

// 20261020 ZJH 起实例的入口（接住异常）
int pluginStart(void* h, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    auto* p = static_cast<SaveInst*>(h);   // 20261020 ZJH 实例
    try {  // 20261031 ZJH C 边界上不许漏异常
        return startImpl(p, szConfig, pApi, pErr, nErrBytes);  // 20261031 ZJH 正常路径：返回 0 起来了，非 0 起不来
    } catch (const std::exception& e) {   // 20261020 ZJH 起线程失败等
        quartzCommCopyStr(pErr, nErrBytes, (std::string("起不来：") + e.what()).c_str());  // 20261031 ZJH 原因写进错误缓冲
    } catch (...) {   // 20261020 ZJH 兜底
        quartzCommCopyStr(pErr, nErrBytes, "起不来：插件内部出错");  // 20261031 ZJH 返回给宿主一句通用的错误
    }
    p->pApi = nullptr;   // 20261020 ZJH 起不来：宿主表不再用
    return 4;   // 20261020 ZJH 起不来
}

// 20261020 ZJH 停实例：叫线程停、等它写完排着的结果（最多约 0.5 s）、关文件
void pluginStop(void* h) {
    auto* p = static_cast<SaveInst*>(h);   // 20261020 ZJH 实例
    p->bStop = true;   // 20261020 ZJH 叫停
    if (p->thr.joinable()) p->thr.join();   // 20261020 ZJH 收尾预算 + 一次写盘（网络目录掉线时会等到系统超时，取舍 F-m）
    std::FILE* f = p->pFile;   // 20261020 ZJH 线程已经关过；兜底（先清指针再关）
    p->pFile = nullptr;        // 20261031 ZJH 先清指针，防二次关闭
    if (f) std::fclose(f);     // 20261031 ZJH 线程没关掉的这里关
    p->pApi = nullptr;   // 20261020 ZJH stop 返回后宿主表失效
}

// 20261020 ZJH 函数表（宿主按 cbSize 认版本）
const QuartzCommVTable g_vt = {
    sizeof(QuartzCommVTable), pluginName, pluginVersion, pluginDescription, pluginCapabilities, pluginParamSpecs, pluginValidate,  // 20261031 ZJH 表大小打头，后面依次是各入口函数
    pluginCreate, pluginDestroy, pluginStart, pluginStop,
};

}   // namespace

extern "C" {  // 20261031 ZJH 下面两个是 C 链接的导出符号，宿主按名字找

QUARTZ_COMM_EXPORT unsigned int quartzCommAbiVersion(void) { return QUARTZ_COMM_ABI_VERSION; }   // 20261020 ZJH 通讯 ABI 版本
QUARTZ_COMM_EXPORT const QuartzCommVTable* quartzCommVTable(void) { return &g_vt; }               // 20261020 ZJH 函数表

}   // extern "C"
