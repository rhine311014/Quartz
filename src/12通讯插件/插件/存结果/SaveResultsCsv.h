#pragma once
// 20261020 ZJH Q15f-P2（设计 docs/superpowers/specs/2026-10-20-quartz-q15f-save-results-design.md R3–R5，取舍 F-c…F-f）：存结果插件的纯逻辑（header-only）。
// 不碰文件、不碰宿主表：参数声明与校验、目录里的 %环境变量% 展开、文件名、表头、行（照 MERLIC save-results 的格式串：全字段加双引号、按值名一列一列）。
// 插件（SaveResults.cpp）与用例共用
#include "CommPluginKit.h"

#include <cstdio>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace quartz::saveresults {

namespace kit = quartz::commkit;  // 20261031 ZJH 插件工具头的命名空间起个短别名

// 20261020 ZJH 文件名格式
enum class FileName {
    Recipe,          // 20261020 ZJH Quartz_recipe-<号>.csv（同配方覆盖上一次的，同 MERLIC「Recipe ID」）
    TimeAndRecipe,   // 20261020 ZJH <UTC yyyyMMddTHHmmssZ>-<号>.csv（缺省，同 MERLIC「Time (ISO 8601) and Recipe ID」）
    DateAndRecipe,   // 20261020 ZJH <本地 yyyyMMdd>-<号>.csv（按日追加、跨零点换文件；Quartz 加的，取舍 F-f）
};

// 20261020 ZJH 设置
struct Settings {
    bool        bAddMeasId = false;          // 20261020 ZJH 加测量号列
    bool        bAddPartId = false;          // 20261020 ZJH 加零件号列
    bool        bAddTiming = false;          // 20261020 ZJH 加计时四列
    char        cDelim = ',';                // 20261020 ZJH 分隔符
    std::string strDirectory = "%LOCALAPPDATA%\\Quartz\\results";   // 20261020 ZJH 目录（可含 %环境变量%）
    FileName    eFileName = FileName::TimeAndRecipe;                // 20261020 ZJH 文件名格式
};

// 20261020 ZJH 实例配置 → 设置（键缺了按缺省；认不出的枚举值按缺省）
inline Settings settingsOf(const kit::InstanceConfig& cfg) {
    Settings s;   // 20261020 ZJH 结果
    s.bAddMeasId = cfg.paramBool("addMeasId", false);   // 20261020 ZJH 加测量号列（MERLIC addmeasurementId）
    s.bAddPartId = cfg.paramBool("addPartId", false);   // 20261020 ZJH 加零件号列
    s.bAddTiming = cfg.paramBool("addTiming", false);   // 20261020 ZJH 加计时四列
    const std::string strDelim = cfg.paramStr("delimiter", "comma");   // 20261020 ZJH 分隔符的名字
    s.cDelim = strDelim == "semicolon" ? ';' : (strDelim == "space" ? ' ' : (strDelim == "tab" ? '\t' : ','));   // 20261020 ZJH 名字 → 字符（认不出 = 逗号）
    s.strDirectory = cfg.paramStr("directory", "%LOCALAPPDATA%\\Quartz\\results");   // 20261020 ZJH 目录（未展开）
    const std::string strName = cfg.paramStr("fileName", "timeAndRecipe");   // 20261020 ZJH 文件名格式的名字
    s.eFileName = strName == "recipe" ? FileName::Recipe : (strName == "dateAndRecipe" ? FileName::DateAndRecipe : FileName::TimeAndRecipe);   // 20261020 ZJH 认不出 = 缺省
    return s;   // 20261020 ZJH 交回
}

// 20261020 ZJH 参数声明（类别照 MERLIC：Additional Data / Formatting / Output）
inline const char* paramSpecsJson() {
    // 20261031 ZJH 返回参数声明的 JSON 数组（几段相邻原始字符串编译期拼成一份）
    return R"([{"key":"addMeasId","title":"加测量号","category":"附加数据","type":"bool","default":false},)"
           R"({"key":"addPartId","title":"加零件号","category":"附加数据","type":"bool","default":false},)"
           R"({"key":"addTiming","title":"加计时","category":"附加数据","type":"bool","default":false,"hint":"执行起止、采集耗时、处理耗时四列"},)"
           R"({"key":"delimiter","title":"分隔符","category":"格式","type":"enum","default":"comma","items":[{"value":"comma","title":"逗号"},{"value":"semicolon","title":"分号"},{"value":"space","title":"空格"},{"value":"tab","title":"制表符"}]},)"
           R"({"key":"directory","title":"目录","category":"输出","type":"text","widget":"directory","default":"%LOCALAPPDATA%\\Quartz\\results","hint":"可以写 %环境变量%（%% 写一个 %）；不存在就建；网络目录掉线时停实例会等到系统超时，建议写本地目录"},)"
           R"({"key":"fileName","title":"文件名","category":"输出","type":"enum","default":"timeAndRecipe","items":[{"value":"recipe","title":"配方号（同配方覆盖上一次的）"},{"value":"timeAndRecipe","title":"UTC 时间 + 配方号"},{"value":"dateAndRecipe","title":"日期 + 配方号（按日追加）"}]}])";
}

// 20261020 ZJH 展开 %名字% 环境变量（fnLookup(名字, &找到) → 值；找不到的原样留着；%% 写一个 %）。
// pMissing 非空时：有找不到的变量置真（评审 A-M7：校验按它判，不在结果里找 %——%% 与值里本来的 % 都合法）
inline std::string expandVars(std::string_view s, const std::function<std::string(const std::string&, bool*)>& fnLookup, bool* pMissing = nullptr) {
    if (pMissing) *pMissing = false;   // 20261020 ZJH 缺省都找到了
    std::string strOut;   // 20261020 ZJH 结果
    std::size_t i = 0;    // 20261020 ZJH 读到哪
    while (i < s.size()) {   // 20261020 ZJH 逐字符扫
        if (s[i] != '%') { strOut.push_back(s[i++]); continue; }   // 20261020 ZJH 普通字符：照抄
        const std::size_t nEnd = s.find('%', i + 1);   // 20261020 ZJH 配对的 %
        if (nEnd == std::string_view::npos) { strOut.append(s.substr(i)); break; }   // 20261020 ZJH 落单的 %：原样
        const std::string strName(s.substr(i + 1, nEnd - i - 1));   // 20261020 ZJH 变量名
        if (strName.empty()) { strOut.push_back('%'); i = nEnd + 1; continue; }   // 20261020 ZJH %% → %
        bool bFound = false;   // 20261020 ZJH 有没有这个变量
        const std::string strValue = fnLookup(strName, &bFound);   // 20261020 ZJH 查（插件里是 GetEnvironmentVariableW，用例里是假表）
        strOut += bFound ? strValue : std::string(s.substr(i, nEnd - i + 1));   // 20261020 ZJH 找不到：原样留着（校验时能看出来）
        if (!bFound && pMissing) *pMissing = true;   // 20261020 ZJH 记下有找不到的
        i = nEnd + 1;   // 20261020 ZJH 跳过 %名字%
    }
    return strOut;   // 20261020 ZJH 交回
}

// 20261020 ZJH 是不是绝对路径（盘符 + 斜杠，或 \\服务器\共享）
inline bool isAbsolutePath(std::string_view s) {
    // 20261031 ZJH 盘符形式：字母、冒号、斜杠
    const bool bDrive = s.size() >= 3 && ((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z')) && s[1] == ':' && (s[2] == '\\' || s[2] == '/');
    // 20261031 ZJH UNC 形式：两个斜杠开头
    const bool bUnc = s.size() >= 3 && (s[0] == '\\' || s[0] == '/') && (s[1] == '\\' || s[1] == '/');
    return bDrive || bUnc;  // 20261031 ZJH 两种都算绝对路径
}

// 20261020 ZJH 目录有没有问题（评审 A-M7：校验与起实例共用这一份判据，结论一致）：返回问题的说法（空 = 没问题）；pExpanded 收展开后的目录
inline std::string directoryProblem(const std::string& strRaw, const std::function<std::string(const std::string&, bool*)>& fnLookup, std::string* pExpanded) {
    bool bMissing = false;   // 20261020 ZJH 有没有找不到的环境变量
    const std::string strDir = expandVars(strRaw, fnLookup, &bMissing);   // 20261020 ZJH 展开后的目录
    if (pExpanded) *pExpanded = strDir;   // 20261020 ZJH 交回展开的
    if (strRaw.empty()) return "目录不能空";   // 20261020 ZJH 空
    if (bMissing) return "目录里有找不到的环境变量：" + strDir;   // 20261020 ZJH 变量没有（原样留在串里，看得出是哪个）
    if (!isAbsolutePath(strDir)) return "目录要写完整路径（如 D:\\data\\results）：" + strDir;   // 20261020 ZJH 相对路径（相对谁说不清）
    return std::string();   // 20261020 ZJH 没问题
}

// 20261020 ZJH 校验：{messages, fields, disabled}（fnLookup 展开目录里的环境变量；不碰磁盘）
inline std::string validateJson(const kit::InstanceConfig& cfg, const std::function<std::string(const std::string&, bool*)>& fnLookup) {
    const Settings s = settingsOf(cfg);   // 20261020 ZJH 设置
    const std::string strProblem = directoryProblem(s.strDirectory, fnLookup, nullptr);   // 20261020 ZJH 目录的问题（同起实例的判据）
    std::string strMsgs;              // 20261020 ZJH 消息
    kit::JsonObjectWriter fields;     // 20261020 ZJH 单项着色
    if (!strProblem.empty()) {   // 20261020 ZJH 目录不行：红（起不来）
        strMsgs = kit::JsonObjectWriter().str("level", "error").str("text", strProblem).text();  // 20261031 ZJH 一条错误消息，带目录的问题
        fields.str("directory", "error");  // 20261031 ZJH 目录这一项标红
    } else if (s.eFileName == FileName::Recipe) {   // 20261020 ZJH 同 MERLIC 手册的提醒（评审 B-M8：说清什么时候算「再开一次」）
        // 20261031 ZJH 一条警告：按配方号起名会清空重写
        strMsgs = kit::JsonObjectWriter().str("level", "warning").str("text", "按配方号起文件名：每次准备配方、每次起这个实例都清空这个配方的文件重写（同 MERLIC）").text();
        fields.str("fileName", "warning");  // 20261031 ZJH 文件名这一项标黄
    }
    // 20261031 ZJH 拼成完整的校验结论，没有要灰掉的项
    return kit::JsonObjectWriter().raw("messages", "[" + strMsgs + "]").raw("fields", fields.text()).raw("disabled", "[]").text();
}

// 20261020 ZJH 下一个后缀：0 → 2 → 3 …（后缀 1 与不带后缀同名，跳过）
inline int nextSuffix(int k) { return k < 2 ? 2 : k + 1; }

// 20261020 ZJH 开着的文件的状态（插件与「要不要换文件」的纯判断共用）
struct OpenState {
    bool                     bOpen = false;   // 20261020 ZJH 有没有开着的文件
    long long                nRecipe = -1;    // 20261020 ZJH 开着的文件是哪个配方的
    std::string              strDate;         // 20261020 ZJH 开文件那天的本地日期（按日格式用）
    std::vector<std::string> vecNames;        // 20261020 ZJH 开着的文件的值名单（表头）
    int                      nSuffix = 0;     // 20261020 ZJH 开着的文件的后缀号（0 = 没有）
};

// 20261020 ZJH 一条结果到了：要不要关掉开着的文件、新文件从哪个后缀起
struct FileDecision {
    const char* szCloseWhy = nullptr;   // 20261020 ZJH 要关的原因（nullptr = 接着写开着的）
    int         nNextSuffix = 0;        // 20261020 ZJH 要开新文件时从哪个后缀起
};

// 20261020 ZJH Q15f 评审 A-I4 / B-I4：这条结果（配方号 nRecipe、今天 strToday、值名单 vecNames）对开着的文件 cur 的判断（纯逻辑，单测全覆盖）
inline FileDecision decideFile(const Settings& s, const OpenState& cur, long long nRecipe, const std::string& strToday, const std::vector<std::string>& vecNames) {
    FileDecision d;   // 20261020 ZJH 结果（缺省接着写）
    if (!cur.bOpen) return d;   // 20261020 ZJH 没开着：从后缀 0 开
    if (cur.nRecipe != nRecipe) { d.szCloseWhy = "配方变了"; return d; }   // 20261020 ZJH 换了配方：关旧的，新配方从后缀 0 起（取舍 F-j）
    if (s.eFileName == FileName::DateAndRecipe && cur.strDate != strToday) { d.szCloseWhy = "换了一天"; return d; }   // 20261020 ZJH 按日：过了零点
    if (cur.vecNames != vecNames) {   // 20261020 ZJH 结果区清单改了：另开一个加后缀的（取舍 F-d）
        d.szCloseWhy = "结果的值名单变了";                 // 20261031 ZJH 关掉旧文件的原因
        d.nNextSuffix = nextSuffix(cur.nSuffix);   // 20261020 ZJH 在当前后缀之后
    }
    return d;   // 20261020 ZJH 交回
}

// 20261020 ZJH Q15f 评审 A-I4 / B-I4：一个非结果事件要不要关开着的文件（nOpenRecipe = 开着的文件的配方号）；返回原因，nullptr = 不关
inline const char* closeReasonOfEvent(int nType, const kit::JsonValue& ev, long long nOpenRecipe) {
    switch (nType) {   // 20261020 ZJH 按事件类型
        case QUARTZ_COMM_EVENT_RECIPE_UNPREPARED: return "卸载了配方";   // 20261020 ZJH 同 MERLIC
        case QUARTZ_COMM_EVENT_RECIPE_PREPARED:   // 20261020 ZJH 准备了别的配方：关旧的（新的等第一条结果再开，取舍 F-g）
            return ev["recipeNo"].toInt(-1) != nOpenRecipe ? "准备了别的配方" : nullptr;  // 20261031 ZJH 准备的配方号与开着的不同才关
        case QUARTZ_COMM_EVENT_STATE_CHANGED: {   // 20261020 ZJH 离开就绪与运行（停机、出错、复位）：关（取舍 F-j）
            const std::string& strTo = ev["to"].toStr();   // 20261020 ZJH 新状态的名字
            // 20261031 ZJH 就绪、单次、连续运行这三种状态不关，其余都关
            return (strTo == "Ready" || strTo == "SingleExecution" || strTo == "ContinuousExecution") ? nullptr : "产线停了";
        }
        default: return nullptr;   // 20261020 ZJH 别的不管
    }
}

// 20261020 ZJH Q15f 评审 A-S1 / B-S1：这个事件是不是新的「准备期」——之后「配方号」格式的文件再开时要清空重写（同 MERLIC：准备配方时开文件、覆盖）；
// 准备期里因为停机 / 出错 / 写失败关了再开的，一律接着写，不清空已写的结果
inline bool startsPreparePeriod(int nType) { return nType == QUARTZ_COMM_EVENT_RECIPE_PREPARED || nType == QUARTZ_COMM_EVENT_RECIPE_UNPREPARED; }

// 20261020 ZJH 文件名（不含目录）。nUtcMs = 开文件那一刻的 UTC 毫秒（时间格式用）；szLocalDate = 本地日期 yyyyMMdd（按日格式用）；nSuffix ≥ 2 时加 -<n>（表头变了另开的，取舍 F-d）
inline std::string fileNameOf(const Settings& s, long long nRecipe, long long nUtcMs, const std::string& strLocalDate, int nSuffix) {
    std::string strBase;   // 20261020 ZJH 不含扩展名
    if (s.eFileName == FileName::Recipe) {  // 20261031 ZJH 「配方号」格式
        strBase = "Quartz_recipe-" + std::to_string(nRecipe);  // 20261031 ZJH Quartz_recipe-配方号
    } else if (s.eFileName == FileName::DateAndRecipe) {       // 20261031 ZJH 「日期 + 配方号」格式
        strBase = strLocalDate + "-" + std::to_string(nRecipe);  // 20261031 ZJH 本地日期-配方号
    } else {  // 20261031 ZJH 缺省：UTC 时间 + 配方号
        // 20261020 ZJH UTC 时间 yyyyMMddTHHmmssZ（同 MERLIC 的「20230120T170327Z」）：按天数换算公历（不依赖时区库）
        long long nSec = nUtcMs / 1000;                 // 20261020 ZJH 秒
        long long nDays = nSec / 86400;                 // 20261020 ZJH 1970-01-01 以来的天数
        const long long nSecOfDay = nSec % 86400;       // 20261020 ZJH 当天的秒
        nDays += 719468;                                // 20261020 ZJH 换到 0000-03-01 为起点（Howard Hinnant 的 civil_from_days）
        const long long nEra = nDays / 146097;                                          // 20261020 ZJH 第几个 400 年（1970 年起为正，不用处理负数）
        const long long nDoe = nDays - nEra * 146097;                                   // 20261020 ZJH 400 年里的第几天 [0, 146096]
        const long long nYoe = (nDoe - nDoe / 1460 + nDoe / 36524 - nDoe / 146096) / 365;   // 20261020 ZJH 400 年里的第几年 [0, 399]
        const long long nDoy = nDoe - (365 * nYoe + nYoe / 4 - nYoe / 100);             // 20261020 ZJH 从 3 月 1 日起算的年内第几天 [0, 365]
        const long long nMp = (5 * nDoy + 2) / 153;                                     // 20261020 ZJH 从 3 月起算的月 [0, 11]
        const long long nDay = nDoy - (153 * nMp + 2) / 5 + 1;                          // 20261020 ZJH 日 [1, 31]
        const long long nMonth = nMp < 10 ? nMp + 3 : nMp - 9;                          // 20261020 ZJH 换回 1 月起算的月 [1, 12]
        const long long nYear = nYoe + nEra * 400 + (nMonth <= 2 ? 1 : 0);              // 20261020 ZJH 1、2 月属于下一年
        char sz[32];   // 20261020 ZJH 格式化
        // 20261031 ZJH 拼出时间串，时分秒由当天的秒数算
        std::snprintf(sz, sizeof(sz), "%04lld%02lld%02lldT%02lld%02lld%02lldZ", nYear, nMonth, nDay, nSecOfDay / 3600, nSecOfDay / 60 % 60, nSecOfDay % 60);
        strBase = std::string(sz) + "-" + std::to_string(nRecipe);                      // 20261031 ZJH 时间串-配方号
    }
    if (nSuffix >= 2) strBase += "-" + std::to_string(nSuffix);  // 20261031 ZJH 后缀 2 起才加「-后缀」
    return strBase + ".csv";  // 20261031 ZJH 加上扩展名返回
}

// 20261021 ZJH HC13-P5（设计 R5-1）：这一格会不会被 Excel / WPS 当公式（以 = + - @ 制表符 回车开头）且不是普通数字。
// 负数测量值（-0.05、-1e-3）照常是数字；「=HYPERLINK(...)」「@SUM(...)」「-1+2」这类当公式。同宿主 RecordExport::csvField 一个口径（插件不链宿主，各留一份）
inline bool looksLikeFormula(std::string_view s) {
    if (s.empty()) return false;  // 20261031 ZJH 空串不是公式
    const char c0 = s.front();   // 20261021 ZJH 首字符
    if (c0 != '=' && c0 != '+' && c0 != '-' && c0 != '@' && c0 != '\t' && c0 != '\r') return false;  // 20261031 ZJH 首字符不是这几个就不会被当公式
    // 20261021 ZJH 普通数字：[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?
    std::size_t i = 0;                                   // 20261021 ZJH 扫描位置
    if (s[i] == '+' || s[i] == '-') ++i;                 // 20261021 ZJH 符号
    std::size_t nDigits = 0;                             // 20261021 ZJH 尾数里的数字个数
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') { ++i; ++nDigits; }  // 20261031 ZJH 读整数部分
    if (i < s.size() && s[i] == '.') { ++i; while (i < s.size() && s[i] >= '0' && s[i] <= '9') { ++i; ++nDigits; } }  // 20261031 ZJH 有小数点就接着读小数部分
    if (nDigits == 0) return true;                       // 20261021 ZJH 符号后面不是数字：公式
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {  // 20261021 ZJH 指数
        ++i;  // 20261031 ZJH 跳过 e
        if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;  // 20261031 ZJH 指数的符号
        std::size_t nExp = 0;  // 20261031 ZJH 指数部分的数字个数
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') { ++i; ++nExp; }  // 20261031 ZJH 读指数的数字
        if (nExp == 0) return true;                      // 20261031 ZJH e 后面没有数字：不是普通数字，当公式
    }
    return i != s.size();                                // 20261021 ZJH 后面还有别的：公式
}

// 20261020 ZJH 一个 CSV 字段：加双引号，里面的双引号写两个（RFC 4180）
// 20261021 ZJH HC13-P5：像公式的前面加一个 '（表格软件按文字显示，不执行）
inline std::string field(std::string_view s) {
    std::string strOut = "\"";   // 20261020 ZJH 结果
    if (looksLikeFormula(s)) strOut.push_back('\'');   // 20261021 ZJH 防公式注入
    for (const char c : s) {     // 20261031 ZJH 逐个字符拷进结果
        if (c == '"') strOut += "\"\"";                // 20261031 ZJH 双引号写两个
        else strOut.push_back(c);                      // 20261031 ZJH 其它字符照抄
    }
    return strOut + "\"";  // 20261031 ZJH 补上结尾的双引号返回
}

// 20261020 ZJH 一条结果里各值的名字（按次序；表头与「表头变了没有」用）
inline std::vector<std::string> valueNames(const kit::JsonValue& rec) {
    std::vector<std::string> vecOut;   // 20261020 ZJH 结果
    const kit::JsonValue& arr = rec["values"];  // 20261031 ZJH 结果记录里的值数组
    for (std::size_t i = 0; i < arr.size(); ++i) vecOut.push_back(arr.at(i)["name"].toStr());  // 20261031 ZJH 按次序收集每个值的名字
    return vecOut;                     // 20261031 ZJH 返回值名单
}

// 20261020 ZJH 表头（不含行结束符）：照 MERLIC 的格式串
inline std::string headerLine(const Settings& s, const std::vector<std::string>& vecNames) {
    const std::string d(1, s.cDelim);   // 20261020 ZJH 分隔符
    std::string strOut = field("Result ID") + d + field("Recipe ID") + d + field("Job ID") + d + field("Status");  // 20261031 ZJH 固定的前四列
    if (s.bAddMeasId) strOut += d + field("Measurement ID");  // 20261031 ZJH 开了测量号就加一列
    if (s.bAddPartId) strOut += d + field("Part ID");         // 20261031 ZJH 开了零件号就加一列
    strOut += d + field("Timestamp");  // 20261031 ZJH 时间戳列
    // 20261031 ZJH 开了计时就加四列：执行起、执行止、采集耗时、处理耗时
    if (s.bAddTiming) strOut += d + field("Execution start") + d + field("Execution end") + d + field("Acquisition duration [ms]") + d + field("Processing duration [ms]");
    for (const std::string& strName : vecNames) strOut += d + field(strName);  // 20261031 ZJH 每个值名一列
    return strOut;                     // 20261031 ZJH 返回表头
}

// 20261020 ZJH 一个值写成 CSV 字段里的文字：串原样（不带 JSON 引号）、数照原文、布尔 true / false、数组 JSON 文字、null 空
inline std::string valueText(const kit::JsonValue& v) {
    switch (v.type()) {  // 20261031 ZJH 按值的 JSON 类型分别转文字
        case kit::JsonValue::Type::String: return v.toStr();  // 20261031 ZJH 字符串原样
        case kit::JsonValue::Type::Number: return v.numberText();  // 20261031 ZJH 数字照 JSON 原文，不重新格式化
        case kit::JsonValue::Type::Bool: return v.toBool() ? "true" : "false";  // 20261031 ZJH 布尔写 true / false
        case kit::JsonValue::Type::Array: return kit::jsonDump(v);              // 20261031 ZJH 数组写成 JSON 文字
        default: return std::string();  // 20261031 ZJH null 与其它写空
    }
}

// 20261020 ZJH 一行（不含行结束符）：结果记录（宿主 RESULT_READY 的全文）→ 照 MERLIC 的格式串；无效的值写空串；没有计时四个都空
inline std::string rowLine(const Settings& s, const kit::JsonValue& rec) {
    const std::string d(1, s.cDelim);   // 20261020 ZJH 分隔符
    // 20261031 ZJH 固定的前四列：结果号、配方号、作业号、状态（状态缺了写占位）
    std::string strOut = field(std::to_string(rec["resultId"].toInt(0))) + d + field(std::to_string(rec["recipeNo"].toInt(0))) + d + field(std::to_string(rec["jobId"].toInt(0))) + d +
                         field(rec["state"].isString() ? rec["state"].toStr() : std::string("<unknown-result-state>"));
    if (s.bAddMeasId) strOut += d + field(rec["measId"].toStr());  // 20261031 ZJH 测量号列
    if (s.bAddPartId) strOut += d + field(rec["partId"].toStr());  // 20261031 ZJH 零件号列
    strOut += d + field(rec["timestamp"].toStr());                 // 20261031 ZJH 时间戳列
    if (s.bAddTiming) {  // 20261031 ZJH 开了计时才写这四列
        const kit::JsonValue& t = rec["timing"];   // 20261020 ZJH 计时（没有 = null）
        // 20261031 ZJH 有计时就写执行起止与两项耗时
        if (t.isObject()) strOut += d + field(t["execStart"].toStr()) + d + field(t["execEnd"].toStr()) + d + field(t["acqMs"].numberText()) + d + field(t["procMs"].numberText());
        else strOut += d + field("") + d + field("") + d + field("") + d + field("");  // 20261031 ZJH 没有计时：四列都写空
    }
    const kit::JsonValue& arr = rec["values"];  // 20261031 ZJH 结果记录里的值数组
    for (std::size_t i = 0; i < arr.size(); ++i) {  // 20261031 ZJH 每个值写一列，次序同表头
        const kit::JsonValue& e = arr.at(i);   // 20261020 ZJH 一个开放结果
        // 20261031 ZJH 无效的值写空，多值的写数组，否则写单值
        strOut += d + field(!e["valid"].toBool() ? std::string() : (e.has("values") ? valueText(e["values"]) : valueText(e["value"])));
    }
    return strOut;  // 20261031 ZJH 返回这一行
}

}   // namespace quartz::saveresults
