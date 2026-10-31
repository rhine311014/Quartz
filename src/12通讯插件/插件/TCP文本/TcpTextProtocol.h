#pragma once
// 20261020 ZJH Q15c-P2（设计 docs/superpowers/specs/2026-10-20-quartz-q15c-tcp-text-design.md R4，取舍 C-c…C-h、C-m）：TCP 文本插件的纯逻辑。
// 不碰套接字、不碰宿主表：命令解析、动作 JSON、应答文字、结果行 / 状态行模板展开、参数声明、校验、设置。插件（TcpText.cpp）与用例共用（header-only）。
// 线上的关键字与应答原因是英文（OK / ERR、"unknown command"：对端程序解析用）；页面上的参数标题、校验消息是中文（取舍 C-g）
#include "CommAbi.h"
#include "CommPluginKit.h"

#include <cctype>
#include <charconv>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace quartz::tcptext {

namespace kit = quartz::commkit;                     // 20261031 ZJH 插件工具头的命名空间起个短别名

constexpr size_t kMaxLineBytes = 4096;               // 20261020 ZJH 一行最多多少字节（取舍 C-e）
constexpr size_t kMaxOutBytes = 1024 * 1024;         // 20261020 ZJH 一个连接的发送积压上限（取舍 C-j）
constexpr const char* kDefaultResultTemplate = "RESULT {resultId} {judge} {values}";   // 20261020 ZJH 缺省结果行
constexpr unsigned long long kPendingTimeoutMs = 30000;   // 20261020 ZJH Q15c 评审 A-M3：动作等 ActionDone 最多多久（宿主队列满会丢事件），过了回 ERR … 0 no answer
constexpr int kKeepAliveIdleMs = 5000;                    // 20261020 ZJH Q15c 评审 A-C1 / B-I5：连接空闲多久开始发保活探测
constexpr int kKeepAliveIntervalMs = 1000;                // 20261020 ZJH 保活探测间隔（Windows 探 10 次不回就断：约 15 s 发现对端断电 / 拔线）
constexpr int kConnectTimeoutMs = 3000;                   // 20261020 ZJH Q15c 评审 A-M5：客户端一次连接最多等多久（对端黑洞时系统要等约 21 s）
constexpr int kMaxReadsPerRound = 16;                     // 20261020 ZJH Q15c 评审 A-M2：一个连接一轮最多读几次（4 KiB 一次：对端一直灌也出得来）
constexpr int kMaxAcceptsPerRound = 16;                   // 20261020 ZJH 一轮最多收几个新连接

// ===========================================================================
// 命令
// ===========================================================================
enum class Verb { Unknown, Auto, Prepare, Unprepare, Single, Start, Halt, Stop, Abort, Reset, Status, Recipes, Result, Ping, Help };

// 20261020 ZJH 一行命令解析的结果
struct Command {
    Verb                     eVerb = Verb::Unknown;   // 20261020 ZJH 动词
    std::string              strVerb;                 // 20261020 ZJH 动词原文转大写（应答里用；空行 = 空）
    std::vector<std::string> vecArgs;                 // 20261020 ZJH 参数（空格 / 制表符分开）
    long long                nNumber = 0;             // 20261020 ZJH PREPARE 的配方号 / RESULT 的结果号（RESULT 不给 = 0）
    std::string              strError;                // 20261020 ZJH 格式错的原因（空 = 没错）
};

// 20261020 ZJH 一段是不是十进制非负整数、且不超过 nMax（只许数字）
inline bool parseUnsigned(std::string_view s, long long nMax, long long* pOut) {
    if (s.empty()) return false;  // 20261031 ZJH 空串不是数
    for (const char c : s) {      // 20261031 ZJH 逐个字符检查
        if (c < '0' || c > '9') return false;  // 20261031 ZJH 有非数字就不收
    }
    // 20261031 ZJH 按十进制解析，溢出或超上限都算失败
    const auto res = std::from_chars(s.data(), s.data() + s.size(), *pOut);
    return res.ec == std::errc() && res.ptr == s.data() + s.size() && *pOut <= nMax;   // 20261020 ZJH Q15c 评审 A-M4：RESULT 4294967297 不回绕成 1 号
}

// 20261020 ZJH Q15c 评审 A-M6：是不是合法 UTF-8（宿主的动作 JSON 只收 UTF-8；GBK 现场常见，当场说清楚比回 JSON 错误原文好）。
// Q15d 起实现挪进工具头（MQTT 插件也要），这里转一下
inline bool isValidUtf8(std::string_view s) { return kit::isValidUtf8(s); }

// 20261020 ZJH 解析一行（不含行结束符）
inline Command parseCommand(std::string_view line) {
    Command c;   // 20261020 ZJH 结果
    // 20261020 ZJH 按空格 / 制表符切
    std::vector<std::string> vecTok;
    size_t i = 0;  // 20261031 ZJH 扫描位置
    while (i < line.size()) {  // 20261031 ZJH 一个词一个词往后切，直到行尾
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;  // 20261031 ZJH 跳过词前的空白
        const size_t nStart = i;  // 20261031 ZJH 这个词的开头
        while (i < line.size() && line[i] != ' ' && line[i] != '\t') ++i;    // 20261031 ZJH 走到词尾
        if (i > nStart) vecTok.emplace_back(line.substr(nStart, i - nStart));  // 20261031 ZJH 非空就收下这个词
    }
    if (vecTok.empty()) return c;   // 20261020 ZJH 空行：动词空、不回
    c.strVerb = vecTok[0];          // 20261031 ZJH 第一个词是动词
    for (char& ch : c.strVerb) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));  // 20261031 ZJH 动词转大写，命令不分大小写
    c.vecArgs.assign(vecTok.begin() + 1, vecTok.end());  // 20261031 ZJH 其余的词都是参数
    // 20261020 ZJH 动词表
    struct Entry { const char* sz; Verb e; int nMinArgs; int nMaxArgs; };  // 20261031 ZJH 动词表的一项：名字、动词、参数个数下限与上限
    static const Entry s_table[] = {                     // 20261031 ZJH 全部认得的动词及各自的参数个数
        // 20261031 ZJH 每个动词允许的参数个数：PREPARE 必带配方号，SINGLE / START 可带测量号与零件号，RESULT 可带结果号
        {"AUTO", Verb::Auto, 0, 0},       {"PREPARE", Verb::Prepare, 1, 1}, {"UNPREPARE", Verb::Unprepare, 0, 0}, {"SINGLE", Verb::Single, 0, 2},
        {"START", Verb::Start, 0, 2},     {"HALT", Verb::Halt, 0, 0},       {"STOP", Verb::Stop, 0, 0},           {"ABORT", Verb::Abort, 0, 0},
        {"RESET", Verb::Reset, 0, 0},     {"STATUS", Verb::Status, 0, 0},   {"RECIPES", Verb::Recipes, 0, 0},     {"RESULT", Verb::Result, 0, 1},
        {"PING", Verb::Ping, 0, 0},       {"HELP", Verb::Help, 0, 0},
    };
    const Entry* pEntry = nullptr;   // 20261020 ZJH 认出的那一项
    for (const Entry& e : s_table) {  // 20261031 ZJH 在表里找这个动词
        if (c.strVerb == e.sz) pEntry = &e;  // 20261031 ZJH 名字相同就记下这一项
    }
    if (!pEntry) {                    // 20261031 ZJH 表里没有：不认得的命令
        c.strError = "unknown command";      // 20261031 ZJH 原因（英文，发给对端）
        return c;                     // 20261031 ZJH 返回带错误的结果
    }
    c.eVerb = pEntry->e;              // 20261031 ZJH 记下认出的动词
    const int nArgs = static_cast<int>(c.vecArgs.size());   // 20261020 ZJH 参数个数
    // 20261020 ZJH 少了参数：只有 PREPARE 有必填参数（Q15c 评审 B-I3：原来的「missing argument」分支走不到）
    if (nArgs < pEntry->nMinArgs) {
        c.strError = "recipe number required";              // 20261031 ZJH 原因
        return c;  // 20261031 ZJH 返回带错误的结果
    }
    if (nArgs > pEntry->nMaxArgs) {  // 20261031 ZJH 参数多了
        c.strError = "too many arguments";  // 20261031 ZJH 原因
        return c;                    // 20261031 ZJH 返回带错误的结果
    }
    // 20261020 ZJH 数字参数：配方号不超过 int32、结果号不超过 uint32
    if (c.eVerb == Verb::Prepare && !parseUnsigned(c.vecArgs[0], 2147483647LL, &c.nNumber)) c.strError = "bad recipe number";
    if (c.eVerb == Verb::Result && nArgs == 1 && !parseUnsigned(c.vecArgs[0], 4294967295LL, &c.nNumber)) c.strError = "bad result id";  // 20261031 ZJH RESULT 带了参数就按结果号解析
    // 20261020 ZJH 测量号 / 零件号要是 UTF-8（Q15c 评审 A-M6）
    for (const std::string& a : c.vecArgs) {  // 20261031 ZJH 每个参数都查一遍
        if (c.strError.empty() && !isValidUtf8(a)) c.strError = "arguments must be UTF-8";  // 20261031 ZJH 前面没错且这个参数不是 UTF-8 才报
    }
    return c;  // 20261031 ZJH 返回解析结果（strError 空表示没错）
}

// 20261020 ZJH 这个动词是不是动作（要控制权限、要等 ActionDone）
inline bool isAction(Verb e) {
    // 20261031 ZJH 九个控制产线的动词算动作
    return e == Verb::Auto || e == Verb::Prepare || e == Verb::Unprepare || e == Verb::Single || e == Verb::Start || e == Verb::Halt || e == Verb::Stop ||
           e == Verb::Abort || e == Verb::Reset;
}

// 20261020 ZJH 动词 → 宿主的动作名（不是动作 = 空）
inline const char* actionName(Verb e) {
    switch (e) {  // 20261031 ZJH 按动词挑动作名
        case Verb::Auto: return "SelectModeAutomatic";  // 20261031 ZJH 切自动模式
        case Verb::Prepare: return "PrepareRecipe";     // 20261031 ZJH 准备配方
        case Verb::Unprepare: return "UnprepareRecipe";  // 20261031 ZJH 卸载配方
        case Verb::Single: return "StartSingleJob";      // 20261031 ZJH 起单次作业
        case Verb::Start: return "StartContinuous";      // 20261031 ZJH 起连续运行
        case Verb::Halt: return "Halt";                  // 20261031 ZJH 暂停
        case Verb::Stop: return "Stop";                  // 20261031 ZJH 停止
        case Verb::Abort: return "Abort";                // 20261031 ZJH 中止
        case Verb::Reset: return "Reset";                // 20261031 ZJH 复位
        default: return "";  // 20261031 ZJH 不是动作：空串
    }
}

// 20261020 ZJH 动作 JSON（queueAction 用）：userId 原样带回 ActionDone
inline std::string actionJson(const Command& c, const std::string& strUserId) {
    kit::JsonObjectWriter w;   // 20261020 ZJH 拼
    w.str("action", actionName(c.eVerb));  // 20261031 ZJH 动作名
    if (c.eVerb == Verb::Prepare) w.num("recipeId", c.nNumber);  // 20261031 ZJH PREPARE 带配方号
    if ((c.eVerb == Verb::Single || c.eVerb == Verb::Start) && !c.vecArgs.empty()) w.str("measId", c.vecArgs[0]);  // 20261031 ZJH SINGLE / START 带了第一个参数就是测量号
    if ((c.eVerb == Verb::Single || c.eVerb == Verb::Start) && c.vecArgs.size() > 1) w.str("partId", c.vecArgs[1]);  // 20261031 ZJH 带了第二个参数就是零件号
    w.str("userId", strUserId);  // 20261031 ZJH 带上 userId（连接序号:命令序号），宿主在 ActionDone 里原样带回
    return w.text();             // 20261031 ZJH 返回拼好的 JSON 文本
}

// ===========================================================================
// 应答（不含行结束符）
// ===========================================================================
// 20261020 ZJH 一条推送 / 应答永远是一行：CR、LF 换成空格
inline std::string oneLine(std::string s) {
    for (char& c : s) {  // 20261031 ZJH 逐个字符看
        if (c == '\r' || c == '\n') c = ' ';  // 20261031 ZJH 回车与换行都换成空格
    }
    return s;            // 20261031 ZJH 返回单行文字
}

// 20261031 ZJH 拼一条 OK 应答：OK 动词，后面可带内容
inline std::string okReply(const std::string& strVerb, const std::string& strRest = std::string()) {
    return oneLine(strRest.empty() ? "OK " + strVerb : "OK " + strVerb + ' ' + strRest);  // 20261031 ZJH 有内容就跟在动词后面，最后压成一行
}

// 20261020 ZJH ERR <动词> <码> <原因>（取舍 C-d：0 = 格式错、1–5 = 宿主当场拒、0x… = 产线拒）；动词空写「-」
inline std::string errReply(const std::string& strVerb, const std::string& strCode, const std::string& strWhy) {
    return oneLine("ERR " + (strVerb.empty() ? std::string("-") : strVerb) + ' ' + strCode + (strWhy.empty() ? std::string() : ' ' + strWhy));  // 20261031 ZJH 拼成一行 ERR 应答
}

// 20261020 ZJH 产线的码写十六进制（同 MERLIC 的 0x2404 写法）
inline std::string hexCode(long long n) {
    char sz[24];  // 20261031 ZJH 格式化缓冲
    std::snprintf(sz, sizeof(sz), "0x%llX", static_cast<unsigned long long>(n));  // 20261031 ZJH 写成大写十六进制，带 0x 前缀
    return sz;    // 20261031 ZJH 返回十六进制文字
}

// 20261020 ZJH ActionDone → 应答：做成了 OK（SINGLE / START 带作业号），没做成 ERR 带码与原因
inline std::string actionDoneReply(const std::string& strVerb, const kit::JsonValue& ev) {
    if (ev["ok"].toBool()) {  // 20261031 ZJH 动作做成了
        const long long nJob = ev["jobId"].toInt(0);   // 20261020 ZJH 它起的作业
        const bool bJob = (strVerb == "SINGLE" || strVerb == "START") && nJob > 0;  // 20261031 ZJH 只有 SINGLE / START 且有作业号时才带作业号
        return okReply(strVerb, bJob ? std::to_string(nJob) : std::string());       // 20261031 ZJH 回 OK，必要时带作业号
    }
    return errReply(strVerb, hexCode(ev["code"].toInt(0)), ev["why"].toStr());      // 20261031 ZJH 没做成：回 ERR，带十六进制码与原因
}

// 20261020 ZJH 布尔写 0 / 1
inline const char* bit(bool b) { return b ? "1" : "0"; }

// 20261020 ZJH STATUS：OK STATUS <状态> <配方号> <作业号> <忙> <接管> <受控> <最近结果号>（Q15c 评审 B-I4：断线后按结果号补用）
inline std::string statusReply(const kit::JsonValue& st) {
    if (!st.isObject()) return errReply("STATUS", "0", "no status");  // 20261031 ZJH 宿主没给状态：回 ERR
    // 20261031 ZJH 按固定次序拼各字段，空格分开
    return okReply("STATUS", st["state"].toStr() + ' ' + std::to_string(st["recipeNo"].toInt(0)) + ' ' + std::to_string(st["jobId"].toInt(0)) + ' ' +
                                 bit(st["busy"].toBool()) + ' ' + bit(st["takenOver"].toBool()) + ' ' + bit(st["remote"].toBool()) + ' ' +
                                 std::to_string(st["lastResultId"].toInt(0)));
}

// 20261020 ZJH RECIPES：OK RECIPES <n>，接着 n 行 RECIPE <号> <已准备> <名字>
inline std::vector<std::string> recipesReply(const kit::JsonValue& arr) {
    std::vector<std::string> vec;   // 20261020 ZJH 各行
    const size_t n = arr.isArray() ? arr.size() : 0;  // 20261031 ZJH 配方个数，不是数组就当 0 个
    vec.push_back(okReply("RECIPES", std::to_string(n)));  // 20261031 ZJH 第一行：配方个数
    for (size_t i = 0; i < n; ++i) {                       // 20261031 ZJH 每个配方一行
        const kit::JsonValue& r = arr.at(i);               // 20261031 ZJH 这个配方的信息
        vec.push_back(oneLine("RECIPE " + std::to_string(r["recipeNo"].toInt(0)) + ' ' + bit(r["prepared"].toBool()) + ' ' + r["name"].toStr()));  // 20261031 ZJH 一行：号、是否已准备、名字
    }
    return vec;  // 20261031 ZJH 返回全部行
}

// 20261020 ZJH 推送「产线出错」：FAULT <码> <原因>（Q15c 评审 B-M9：原来叫 ERROR，与应答的 ERR 前三个字符相同，按前缀判的对端会认错）
inline std::string faultLine(long long nCode, const std::string& strWhy) {
    return oneLine("FAULT " + hexCode(nCode) + (strWhy.empty() ? std::string() : ' ' + strWhy));  // 20261031 ZJH 原因为空时不带尾巴
}

// 20261020 ZJH 推送「丢了事件」：DROPPED <n>（Q15c 评审 B-M14：宿主队列满丢最旧的，对端该知道漏了结果、按 STATUS 的最近结果号补）
inline std::string droppedLine(long long nDropped) {
    return "DROPPED " + std::to_string(nDropped);  // 20261031 ZJH 带上丢掉的事件数
}

// 20261031 ZJH HELP 的应答：列出全部认得的命令
inline std::string helpReply() {
    return okReply("HELP", "AUTO PREPARE UNPREPARE SINGLE START HALT STOP ABORT RESET STATUS RECIPES RESULT PING HELP");  // 20261031 ZJH OK HELP 后跟全部命令名
}

// ===========================================================================
// 模板（取舍 C-h）
// ===========================================================================
// 20261020 ZJH 一个 JSON 值写进一行：字符串原样、数照原文、布尔 true / false、null 空、数组用逗号连
inline std::string valueText(const kit::JsonValue& v) {
    switch (v.type()) {  // 20261031 ZJH 按值的 JSON 类型分别转文字
        case kit::JsonValue::Type::String: return v.toStr();  // 20261031 ZJH 字符串原样
        case kit::JsonValue::Type::Number: return v.numberText();  // 20261031 ZJH 数字照 JSON 原文
        case kit::JsonValue::Type::Bool: return v.toBool() ? "true" : "false";  // 20261031 ZJH 布尔写 true / false
        case kit::JsonValue::Type::Array: {                        // 20261031 ZJH 数组：各元素用逗号连
            std::string s;   // 20261020 ZJH 逗号连
            for (size_t i = 0; i < v.size(); ++i) s += (i ? "," : "") + valueText(v.at(i));  // 20261031 ZJH 逐个元素转文字，第二个起前面加逗号
            return s;        // 20261031 ZJH 返回连好的文字
        }
        default: return std::string();  // 20261031 ZJH null 与其它写空
    }
}

// 20261020 ZJH 结果记录里一个开放结果的文字（无效 = 空；多值用逗号连）
inline std::string resultValueText(const kit::JsonValue& entry) {
    if (!entry["valid"].toBool()) return std::string();           // 20261031 ZJH 无效的值写空
    if (entry.has("values")) return valueText(entry["values"]);   // 20261020 ZJH 多值
    return valueText(entry["value"]);  // 20261031 ZJH 单值
}

// 20261020 ZJH 按名字找开放结果（没有 = null）
inline const kit::JsonValue& resultEntry(const kit::JsonValue& rec, std::string_view name) {
    const kit::JsonValue& arr = rec["values"];  // 20261031 ZJH 结果记录里的值数组
    for (size_t i = 0; i < arr.size(); ++i) {   // 20261031 ZJH 逐个比对名字
        if (arr.at(i)["name"].toStr() == name) return arr.at(i);  // 20261031 ZJH 名字相同就返回这一项
    }
    return kit::JsonValue::nullValue();         // 20261031 ZJH 没找到：返回共享的 null 值
}

// 20261020 ZJH 结果行的一个占位 → 文字；认不出返回假
inline bool resultField(const kit::JsonValue& rec, std::string_view name, std::string* pOut) {
    static const char* const s_plain[] = {"resultId", "jobId", "recipeNo", "state", "judge", "station", "jobStart", "measId", "partId"};   // 20261020 ZJH 直接取的字段
    for (const char* sz : s_plain) {  // 20261031 ZJH 先查直接取的字段
        if (name == sz) { *pOut = valueText(rec[name]); return true; }          // 20261031 ZJH 名字相同就直接取这个字段
    }
    if (name == "time") { *pOut = valueText(rec["timestamp"]); return true; }   // 20261020 ZJH 结果的时刻
    if (name == "values") {   // 20261020 ZJH 全部：名字=值，分号连
        std::string s;        // 20261031 ZJH 拼出的文字
        const kit::JsonValue& arr = rec["values"];  // 20261031 ZJH 结果记录里的值数组
        for (size_t i = 0; i < arr.size(); ++i) s += (i ? ";" : "") + arr.at(i)["name"].toStr() + '=' + resultValueText(arr.at(i));  // 20261031 ZJH 逐个写成「名字=值」，第二个起前面加分号
        *pOut = s;            // 20261031 ZJH 交出拼好的文字
        return true;          // 20261031 ZJH 认得这个占位
    }
    if (name.size() > 2 && name.substr(0, 2) == "v:") {   // 20261020 ZJH 一个开放结果
        const kit::JsonValue& e = resultEntry(rec, name.substr(2));  // 20261031 ZJH 按名字找这个开放结果
        *pOut = e.isObject() ? resultValueText(e) : std::string();   // 20261031 ZJH 找到就转文字，找不到写空
        return true;  // 20261031 ZJH 认得这个占位
    }
    return false;     // 20261031 ZJH 认不出的占位
}

// 20261020 ZJH 状态行的一个占位
inline bool stateField(const kit::JsonValue& ev, std::string_view name, std::string* pOut) {
    if (name == "from" || name == "to" || name == "stateCode") { *pOut = valueText(ev[name]); return true; }  // 20261031 ZJH 只认这三个占位，取事件里的同名字段
    return false;  // 20261031 ZJH 认不出的占位
}

// 20261020 ZJH 展开模板：{名字} 换成值、{{ }} 是字面花括号、认不出的占位与没闭合的 { 原样留着；fnField 认占位；pUnknown 不空时把认不出的占位收集进去（校验用）
template <class Fn>
std::string expandTemplate(std::string_view tpl, Fn fnField, std::vector<std::string>* pUnknown = nullptr) {
    std::string out;   // 20261020 ZJH 结果
    size_t i = 0;      // 20261031 ZJH 扫描位置
    while (i < tpl.size()) {  // 20261031 ZJH 逐个字符扫模板
        const char c = tpl[i];  // 20261031 ZJH 当前字符
        if (c == '{' && i + 1 < tpl.size() && tpl[i + 1] == '{') { out.push_back('{'); i += 2; continue; }   // 20261020 ZJH {{ → {
        if (c == '}' && i + 1 < tpl.size() && tpl[i + 1] == '}') { out.push_back('}'); i += 2; continue; }   // 20261020 ZJH }} → }
        if (c == '{') {         // 20261031 ZJH 单个左花括号：占位开始
            const size_t nEnd = tpl.find('}', i + 1);                        // 20261031 ZJH 找配对的右花括号
            if (nEnd == std::string_view::npos) { out.append(tpl.substr(i)); break; }   // 20261020 ZJH 没闭合：原样
            const std::string_view name = tpl.substr(i + 1, nEnd - i - 1);   // 20261020 ZJH 占位名
            std::string strVal;   // 20261020 ZJH 值
            if (fnField(name, &strVal)) out += strVal;     // 20261031 ZJH 认得就换成值
            else {                // 20261031 ZJH 认不出的占位
                out.append(tpl.substr(i, nEnd - i + 1));   // 20261020 ZJH 认不出：原样
                if (pUnknown) pUnknown->emplace_back(tpl.substr(i, nEnd - i + 1));  // 20261031 ZJH 校验时收集认不出的占位
            }
            i = nEnd + 1;  // 20261031 ZJH 跳过整个占位
            continue;      // 20261031 ZJH 接着扫
        }
        out.push_back(c);  // 20261031 ZJH 普通字符照抄
        ++i;               // 20261031 ZJH 下一个字符
    }
    return oneLine(out);   // 20261031 ZJH 展开后压成一行返回
}

// 20261031 ZJH 按结果记录展开结果行模板
inline std::string expandResult(std::string_view tpl, const kit::JsonValue& rec) {
    return expandTemplate(tpl, [&rec](std::string_view n, std::string* p) { return resultField(rec, n, p); });  // 20261031 ZJH 用结果字段来认占位
}
// 20261020 ZJH RESULT 查询的应答：OK RESULT <按模板展开的一行>（Q15c 评审 B-I2：应答一律 OK / ERR 开头，与推送分得开）
inline std::string resultReply(std::string_view tpl, const kit::JsonValue& rec) {
    return "OK RESULT " + expandResult(tpl, rec);  // 20261031 ZJH 应答以 OK RESULT 开头，后跟展开的一行
}
// 20261031 ZJH 按状态变化事件展开状态行模板
inline std::string expandState(std::string_view tpl, const kit::JsonValue& ev) {
    return expandTemplate(tpl, [&ev](std::string_view n, std::string* p) { return stateField(ev, n, p); });  // 20261031 ZJH 用状态字段来认占位
}

// 20261020 ZJH 模板里认不出的占位（校验用）
inline std::vector<std::string> unknownPlaceholders(std::string_view tpl, bool bResult) {
    std::vector<std::string> vec;   // 20261020 ZJH 结果
    const kit::JsonValue empty;     // 20261020 ZJH 拿空记录跑一遍
    if (bResult) expandTemplate(tpl, [&empty](std::string_view n, std::string* p) { return resultField(empty, n, p); }, &vec);  // 20261031 ZJH 结果行模板：用结果字段认占位，收集认不出的
    else expandTemplate(tpl, [&empty](std::string_view n, std::string* p) { return stateField(empty, n, p); }, &vec);           // 20261031 ZJH 状态行模板：用状态字段认占位
    return vec;                     // 20261031 ZJH 返回认不出的占位列表
}

// ===========================================================================
// 设置、参数声明、校验
// ===========================================================================
// 20261020 ZJH 一个实例的设置（从收拾过的参数取）
struct Settings {
    bool        bServer = true;                     // 20261020 ZJH 服务端（假 = 客户端）
    std::string strBind = "0.0.0.0";                // 20261020 ZJH 监听地址
    std::string strHost;                            // 20261020 ZJH 对端地址（客户端）
    int         nPort = 23000;                      // 20261020 ZJH 端口
    int         nMaxClients = 4;                    // 20261020 ZJH 最多连接数（服务端）
    double      dReconnectSec = 2.0;                // 20261020 ZJH 重连间隔（客户端）
    std::string strTerm = "\r\n";                   // 20261020 ZJH 发的行结束符
    std::string strResultTemplate = kDefaultResultTemplate;   // 20261020 ZJH 结果行（空 = 不推）
    std::string strStateTemplate;                   // 20261020 ZJH 状态行（空 = 不推）
    bool        bSendErrors = true;                 // 20261020 ZJH 推错误
};

// 20261031 ZJH 从实例配置取出设置，缺的键按缺省
inline Settings settingsOf(const kit::InstanceConfig& cfg) {
    Settings s;   // 20261020 ZJH 结果
    s.bServer = cfg.paramStr("mode", "server") != "client";  // 20261031 ZJH 除非写明 client，否则是服务端
    s.strBind = cfg.paramStr("bind", "0.0.0.0");             // 20261031 ZJH 监听地址
    s.strHost = cfg.paramStr("host");                        // 20261031 ZJH 对端地址
    s.nPort = static_cast<int>(cfg.paramInt("port", 23000));          // 20261031 ZJH 端口
    s.nMaxClients = static_cast<int>(cfg.paramInt("maxClients", 4));  // 20261031 ZJH 最多连接数
    s.dReconnectSec = cfg.paramReal("reconnectSec", 2.0);             // 20261031 ZJH 重连间隔（秒）
    const std::string strTerm = cfg.paramStr("terminator", "crlf");   // 20261020 ZJH crlf / lf / cr
    s.strTerm = strTerm == "lf" ? "\n" : (strTerm == "cr" ? "\r" : "\r\n");  // 20261031 ZJH 名字换成实际字符，认不出按 CR LF
    // 20261031 ZJH 结果行：键在就用它（空也算），键缺了用缺省模板
    s.strResultTemplate = cfg.objParams.has("resultTemplate") ? cfg.paramStr("resultTemplate") : std::string(kDefaultResultTemplate);
    s.strStateTemplate = cfg.paramStr("stateTemplate");                      // 20261031 ZJH 状态行模板（缺省空，不推）
    s.bSendErrors = cfg.paramBool("sendErrors", true);                       // 20261031 ZJH 推不推错误
    return s;  // 20261031 ZJH 返回设置
}

// 20261020 ZJH 点分十进制的 IPv4（四段 0–255，不许前导零以外的东西）
inline bool isIpv4(std::string_view s) {
    int nParts = 0;   // 20261020 ZJH 段数
    size_t i = 0;     // 20261031 ZJH 扫描位置
    while (true) {    // 20261031 ZJH 逐段读，直到读完四段或出错
        size_t nStart = i;  // 20261031 ZJH 这一段的开头
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') ++i;  // 20261031 ZJH 读这一段的数字
        if (i == nStart || i - nStart > 3) return false;         // 20261031 ZJH 一段要有 1 到 3 位数字
        int n = 0;   // 20261020 ZJH 这一段的值（最多 3 位数字，不会溢出）
        (void)std::from_chars(s.data() + nStart, s.data() + i, n);  // 20261031 ZJH 转成数，前面已保证全是数字
        if (n > 255) return false;  // 20261031 ZJH 超过 255 不合法
        ++nParts;                   // 20261031 ZJH 读完一段
        if (i == s.size()) return nParts == 4;                      // 20261031 ZJH 读到结尾时正好四段才合法
        if (s[i] != '.' || nParts == 4) return false;               // 20261031 ZJH 段后面必须是点，且不能超过四段
        ++i;                        // 20261031 ZJH 跳过点
    }
}

// 20261020 ZJH 参数声明（页面顺序 = 声明顺序；标题中文，取舍 C-g）
inline const char* paramSpecsJson() {
    // 20261031 ZJH 返回参数声明的 JSON 数组（几段相邻原始字符串编译期拼成一份）
    return R"([{"key":"mode","title":"连接方式","category":"连接","type":"enum","default":"server",)"
           R"("items":[{"value":"server","title":"服务端（等对端来连）"},{"value":"client","title":"客户端（去连对端）"}]},)"
           R"({"key":"bind","title":"监听地址","category":"连接","type":"text","default":"0.0.0.0","hint":"0.0.0.0 = 本机全部网卡；127.0.0.1 = 只许本机连"},)"
           R"({"key":"host","title":"对端地址","category":"连接","type":"text","default":"","hint":"客户端模式：对端的 IPv4 地址（或 localhost）"},)"
           R"({"key":"port","title":"端口","category":"连接","type":"int","default":23000,"min":1,"max":65535},)"
           R"({"key":"maxClients","title":"最多连接数","category":"连接","type":"int","default":4,"min":1,"max":16,"hint":"服务端模式：满了再来的回一行 ERR 就关"},)"
           R"({"key":"reconnectSec","title":"重连间隔","category":"连接","type":"real","default":2,"min":0.5,"max":60,"step":0.5,"suffix":"s"},)"
           R"({"key":"terminator","title":"行结束符","category":"协议","type":"enum","default":"crlf",)"
           R"("items":[{"value":"crlf","title":"CR LF"},{"value":"lf","title":"LF"},{"value":"cr","title":"CR"}],"hint":"发的时候用；收的时候 CR、LF、CR LF 都认"},)"
           R"({"key":"resultTemplate","title":"结果行","category":"协议","type":"text","default":"RESULT {resultId} {judge} {values}",)"
           R"("hint":"占位 {resultId} {jobId} {recipeNo} {state} {judge} {station} {time} {jobStart} {measId} {partId} {values} {v:名字}，{{ }} 是花括号；空 = 不推结果"},)"
           R"({"key":"stateTemplate","title":"状态行","category":"协议","type":"text","default":"","hint":"占位 {from} {to} {stateCode}；空 = 不推状态"},)"
           // 20261029 ZJH 全仓审核 A4-7：提示跟上评审 B-M9 的改名——实际推的是 FAULT（faultLine），不是 ERROR
           R"({"key":"sendErrors","title":"推错误","category":"协议","type":"bool","default":true,"hint":"产线出错时推一行 FAULT <码> <原因>"}])";
}

// 20261020 ZJH 校验：{messages, fields, disabled}（每改一项页面就调一次：只看配置本身，不碰网络）
inline std::string validateJson(const kit::InstanceConfig& cfg) {
    const Settings s = settingsOf(cfg);   // 20261020 ZJH 设置
    std::vector<std::pair<std::string, std::string>> vecMsg;      // 20261020 ZJH (级别, 文字)
    std::vector<std::pair<std::string, std::string>> vecFields;   // 20261020 ZJH (键, 级别)
    // 20261031 ZJH 客户端没填对端地址
    if (!s.bServer && s.strHost.empty()) {
        vecMsg.emplace_back("error", "客户端模式要填对端地址");              // 20261031 ZJH 报错
        vecFields.emplace_back("host", "error");                  // 20261031 ZJH 对端地址标红
    } else if (!s.bServer && s.strHost == "0.0.0.0") {            // 20261031 ZJH 客户端填了 0.0.0.0
        // 20261020 ZJH Q15c 评审 A-M5：0.0.0.0 是「本机全部网卡」，不是一个能连的对端
        vecMsg.emplace_back("error", "对端地址不能是 0.0.0.0");
        vecFields.emplace_back("host", "error");  // 20261031 ZJH 对端地址标红
    } else if (!s.bServer && s.strHost != "localhost" && !isIpv4(s.strHost)) {  // 20261031 ZJH 客户端填的不是 IPv4 也不是 localhost
        // 20261020 ZJH 不解析主机名：解析可能卡住几秒，停实例就要等这么久（取舍 C-m）
        vecMsg.emplace_back("error", "对端地址要写 IPv4 地址（如 192.168.1.10）或 localhost");
        vecFields.emplace_back("host", "error");  // 20261031 ZJH 对端地址标红
    }
    // 20261031 ZJH 服务端的监听地址不是 IPv4
    if (s.bServer && !isIpv4(s.strBind)) {
        vecMsg.emplace_back("error", "监听地址要写 IPv4 地址（0.0.0.0 = 全部网卡）");  // 20261031 ZJH 报错
        vecFields.emplace_back("bind", "error");  // 20261031 ZJH 监听地址标红
    } else if (s.bServer && s.strBind != "127.0.0.1") {                  // 20261031 ZJH 服务端且不是只许本机
        // 20261029 ZJH 全仓审核 A4-6：对外开放给黄色提醒（照 REST / OPC UA 的校验）。本协议没有认证、不加密，授予了控制时
        // 同网段任何主机连上发 START / ABORT / HALT 就执行。缺省 0.0.0.0 **不改**：实例配置没写 bind 键时宿主按声明的缺省补
        // （CommPluginModel 的 tidyCommParams），改缺省会把现场对外监听的实例悄悄改成只许本机、PLC 连不上
        vecMsg.emplace_back("warning", "对其他电脑开放：TCP 文本没有认证、不加密，授予了控制时同网段任何主机连上就能启停产线；只放在可信网段，或改成 127.0.0.1");
        vecFields.emplace_back("bind", "warning");  // 20261031 ZJH 监听地址标黄
    }
    if (s.nPort < 1024) {  // 20261031 ZJH 端口小于 1024 提醒
        vecMsg.emplace_back("warning", "端口小于 1024：可能要管理员权限、或与系统服务冲突");  // 20261031 ZJH 提醒可能要管理员权限
        vecFields.emplace_back("port", "warning");                      // 20261031 ZJH 端口标黄
    }
    const std::vector<std::string> vecBadResult = unknownPlaceholders(s.strResultTemplate, true);   // 20261020 ZJH 结果行认不出的占位
    if (!vecBadResult.empty()) {  // 20261031 ZJH 结果行有认不出的占位
        std::string strList;      // 20261031 ZJH 拼成空格分开的列表
        for (const std::string& b : vecBadResult) strList += (strList.empty() ? "" : " ") + b;      // 20261031 ZJH 逐个接上
        vecMsg.emplace_back("warning", "结果行模板里认不出的占位（原样发出去）：" + strList);  // 20261031 ZJH 报警告，列出认不出的占位
        vecFields.emplace_back("resultTemplate", "warning");               // 20261031 ZJH 结果行模板标黄
    }
    const std::vector<std::string> vecBadState = unknownPlaceholders(s.strStateTemplate, false);   // 20261020 ZJH 状态行认不出的占位
    if (!vecBadState.empty()) {  // 20261031 ZJH 状态行有认不出的占位
        std::string strList;     // 20261031 ZJH 拼成空格分开的列表
        for (const std::string& b : vecBadState) strList += (strList.empty() ? "" : " ") + b;      // 20261031 ZJH 逐个接上
        vecMsg.emplace_back("warning", "状态行模板里认不出的占位（原样发出去）：" + strList);  // 20261031 ZJH 报警告，列出认不出的占位
        vecFields.emplace_back("stateTemplate", "warning");                // 20261031 ZJH 状态行模板标黄
    }
    if (s.strResultTemplate.empty()) vecMsg.emplace_back("info", "结果行模板是空的：不推结果（RESULT 命令照样能查）");  // 20261031 ZJH 结果行为空：提示不推结果
    // 20261020 ZJH 拼 JSON
    std::string strMsgs;  // 20261031 ZJH 消息数组的内容
    for (const auto& m : vecMsg) strMsgs += (strMsgs.empty() ? "" : ",") + kit::JsonObjectWriter().str("level", m.first).str("text", m.second).text();  // 20261031 ZJH 每条消息拼成一个对象，逗号分开
    kit::JsonObjectWriter fields;  // 20261031 ZJH 单项着色的对象
    for (const auto& f : vecFields) fields.str(f.first, f.second);  // 20261031 ZJH 每个要着色的键写进去
    const char* szDisabled = s.bServer ? R"(["host","reconnectSec"])" : R"(["bind","maxClients"])";   // 20261020 ZJH 另一种模式的项压灰
    return kit::JsonObjectWriter().raw("messages", "[" + strMsgs + "]").raw("fields", fields.text()).raw("disabled", szDisabled).text();  // 20261031 ZJH 拼成完整的校验结论
}

}   // namespace quartz::tcptext
