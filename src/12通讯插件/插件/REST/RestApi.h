#pragma once
// 20261020 ZJH Q15e-P2（设计 docs/superpowers/specs/2026-10-20-quartz-q15e-rest-design.md R3–R8、R11，取舍 E-b…E-g）：REST 插件的 API 纯逻辑（header-only）。
// 不碰套接字、不直接碰宿主表：参数声明与校验、宿主事件 → 五个库（动作 / 作业 / 事件 / 结果 / 错误）、请求 → 应答（路径、方法、JSON 照 MERLIC 的 OpenAPI v1.2.0）。
// 宿主一侧经 HostPort 的三个函数（状态、配方表、动作入队）进来：插件给真的，用例给假的。网页与 OpenAPI 文字在 RestAssets.h
#include "CommAbi.h"
#include "CommPluginKit.h"
#include "RestAssets.h"
#include "RestHttp.h"
#include "RestStore.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace quartz::restapi {

namespace kit = quartz::commkit;
namespace rh = quartz::resthttp;
namespace rs = quartz::reststore;

constexpr std::size_t kFixedStoreBytes = 1024 * 1024;   // 20261020 ZJH 动作与作业库固定 1 MB（同 MERLIC）
constexpr const char* kJson = "application/json";       // 20261020 ZJH JSON 的 Content-Type
constexpr const char* kApiPrefix = "/api/v1";           // 20261020 ZJH API 的前缀（同 MERLIC 的 servers）
constexpr std::size_t kMaxPageBytes = 2 * 1024 * 1024;  // 20261020 ZJH Q15e 评审 A-I4：一页列表的字节预算

// ===========================================================================
// 20261020 ZJH 参数
// ===========================================================================
struct Settings {
    std::string strBind = "127.0.0.1";   // 20261020 ZJH 监听地址（IPv4；0.0.0.0 = 全部网卡）
    int         nPort = 8040;            // 20261020 ZJH 端口
    bool        bServeWebApp = true;     // 20261020 ZJH 发内置网页
    int         nEventMb = 64;           // 20261020 ZJH 事件库容量（MB）
    int         nResultMb = 128;         // 20261020 ZJH 结果库容量
    int         nErrorMb = 16;           // 20261020 ZJH 错误库容量
    int         nRetainPercent = 70;     // 20261020 ZJH 回收后留下多少（%）
    double      dStartWaitSec = 3.0;     // 20261020 ZJH Q15e 评审 B-I5：开始作业的 POST 最多等多久的结论（取舍 E-e）
    double      dIdleTimeoutSec = 60.0;  // 20261020 ZJH Q15e 评审 B-I5：连接空闲多久关
};

inline Settings settingsOf(const kit::InstanceConfig& cfg) {
    Settings s;   // 20261020 ZJH 结果
    s.strBind = cfg.paramStr("bindAddress", "127.0.0.1");
    s.nPort = static_cast<int>(cfg.paramInt("port", 8040));
    s.bServeWebApp = cfg.paramBool("serveWebApp", true);
    s.nEventMb = static_cast<int>(cfg.paramInt("eventStoreMb", 64));
    s.nResultMb = static_cast<int>(cfg.paramInt("resultStoreMb", 128));
    s.nErrorMb = static_cast<int>(cfg.paramInt("errorStoreMb", 16));
    s.nRetainPercent = static_cast<int>(cfg.paramInt("retentionPercent", 70));
    s.dStartWaitSec = cfg.paramReal("startWaitSec", 3.0);
    s.dIdleTimeoutSec = cfg.paramReal("idleTimeoutSec", 60.0);
    return s;
}

// 20261020 ZJH 参数声明（类别照 MERLIC：HTTP Server / In-Memory Database）
inline const char* paramSpecsJson() {
    return R"([{"key":"bindAddress","title":"监听地址","category":"HTTP 服务","type":"text","default":"127.0.0.1","hint":"IPv4；127.0.0.1 = 只本机，0.0.0.0 = 全部网卡"},)"
           R"({"key":"port","title":"端口","category":"HTTP 服务","type":"int","default":8040,"min":1,"max":65535},)"
           R"({"key":"serveWebApp","title":"发内置网页","category":"HTTP 服务","type":"bool","default":true,"hint":"浏览器打开 http://地址:端口/"},)"
           R"({"key":"startWaitSec","title":"开始作业等结论","category":"HTTP 服务","type":"real","default":3,"min":0,"max":30,"step":0.5,"suffix":"s","hint":"开始作业的请求最多等多久（等到了应答带作业号）"},)"
           R"({"key":"idleTimeoutSec","title":"空闲断开","category":"HTTP 服务","type":"real","default":60,"min":0.1,"max":3600,"step":1,"suffix":"s"},)"
           R"({"key":"eventStoreMb","title":"事件库容量","category":"内存数据库","type":"int","default":64,"min":1,"max":4096,"suffix":"MB"},)"
           R"({"key":"resultStoreMb","title":"结果库容量","category":"内存数据库","type":"int","default":128,"min":1,"max":4096,"suffix":"MB"},)"
           R"({"key":"errorStoreMb","title":"错误库容量","category":"内存数据库","type":"int","default":16,"min":1,"max":4096,"suffix":"MB"},)"
           R"({"key":"retentionPercent","title":"回收后保留","category":"内存数据库","type":"int","default":70,"min":10,"max":95,"suffix":"%","hint":"库满了从最旧的丢，丢到只剩这么多"}])";
}

// 20261020 ZJH 点分十进制 IPv4（四段 0–255，不许前导多余的位）
inline bool isIpv4(std::string_view s) {
    int nParts = 0;   // 20261020 ZJH 段数
    std::size_t i = 0;
    for (;;) {
        const std::size_t nStart = i;   // 20261020 ZJH 这一段的开头
        int n = 0;                      // 20261020 ZJH 这一段的值
        while (i < s.size() && s[i] >= '0' && s[i] <= '9' && i - nStart < 3) n = n * 10 + (s[i++] - '0');
        if (i == nStart || n > 255 || (i < s.size() && s[i] >= '0' && s[i] <= '9')) return false;
        if (i - nStart > 1 && s[nStart] == '0') return false;   // 20261020 ZJH Q15e 评审 A-M12a：010 这种前导零（inet_pton 各家解释不一）
        ++nParts;
        if (i == s.size()) return nParts == 4;
        if (s[i] != '.' || nParts == 4) return false;
        ++i;
    }
}

// 20261020 ZJH 校验：{messages, fields, disabled}（只看配置本身；端口被占要起了才知道）
inline std::string validateJson(const kit::InstanceConfig& cfg) {
    const Settings s = settingsOf(cfg);   // 20261020 ZJH 设置
    std::string strMsgs;                  // 20261020 ZJH 消息
    kit::JsonObjectWriter fields;         // 20261020 ZJH 单项着色
    if (!isIpv4(s.strBind)) {
        strMsgs += kit::JsonObjectWriter().str("level", "error").str("text", "监听地址要写 IPv4 地址（127.0.0.1 只本机、0.0.0.0 全部网卡）").text();
        fields.str("bindAddress", "error");
    } else if (s.strBind != "127.0.0.1") {   // 20261020 ZJH 对外开放：提醒没有认证与加密（同 MERLIC 手册的安全说明）
        strMsgs += kit::JsonObjectWriter().str("level", "warning").str("text", "对其他电脑开放：REST 没有认证、不加密，只放在可信网段").text();
        fields.str("bindAddress", "warning");
    }
    return kit::JsonObjectWriter().raw("messages", "[" + strMsgs + "]").raw("fields", fields.text()).raw("disabled", "[]").text();
}

// ===========================================================================
// 20261020 ZJH 宿主那一侧与应答
// ===========================================================================
// 20261020 ZJH 宿主的三个口子（插件里接宿主表，用例里接假的）
struct HostPort {
    std::function<std::string()> fnStatus;    // 20261020 ZJH 状态快照 JSON（getStatus）
    std::function<std::string()> fnRecipes;   // 20261020 ZJH 配方表 JSON 数组（getRecipes）
    std::function<int(const std::string& strJson, std::string* pErr)> fnQueue;   // 20261020 ZJH 动作入队（queueAction 的返回码：0 = 入队）
};

// 20261020 ZJH 一个应答
struct Reply {
    int                nStatus = 200;            // 20261020 ZJH 状态码
    std::string        strContentType = kJson;   // 20261020 ZJH Content-Type
    std::string        strBody;                  // 20261020 ZJH 体
    std::string        strExtraHeaders;          // 20261020 ZJH 额外的头（405 的 Allow）
    unsigned long long nWaitAction = 0;          // 20261020 ZJH 非 0：开始作业——等这个动作有结论（或 3 s）再回，体到时候按 recipeActionReply 拼（取舍 E-e）
};

// 20261020 ZJH ApiError：{kind: NotFound | BadRequest | Generic, message}
inline Reply apiError(int nStatus, const char* szKind, const std::string& strMessage) {
    Reply r;   // 20261020 ZJH 结果
    r.nStatus = nStatus;
    r.strBody = kit::JsonObjectWriter().str("kind", szKind).str("message", strMessage).text();
    return r;
}

// 20261020 ZJH 宿主的动作名 → MERLIC 的 ActionType（error.cause 用）
inline std::string actionTypeOf(const std::string& strHostAction) {
    return strHostAction == "SelectModeAutomatic" ? std::string("SelectMode") : strHostAction;
}

// 20261020 ZJH Q15e 评审 A-M3 / B-I6：MERLIC 的 component 是「错误出在哪个组件」——按 Quartz 码 0xSCNN 的 C 位定：8（通道：PLC 区域读写、主从链路）→ Communicator，
// 别的（1 产线、2 方案 / 配方、4 控制服务）→ VisionSystem。原来按宿主事件的 source（谁发的命令）映射，同一种错误跟着发命令的一方变
inline const char* componentOfCode(long long nCode) { return ((nCode >> 8) & 0xF) == 0x8 ? "Communicator" : "VisionSystem"; }

// 20261020 ZJH Q15e 评审 B-M7：severity 按码的 S 位：1 关键 → Critical，4 警告 → Warning，别的 → Error
inline const char* severityOfCode(long long nCode) {
    const long long nS = (nCode >> 12) & 0xF;   // 20261020 ZJH S 位
    return nS == 1 ? "Critical" : (nS == 4 ? "Warning" : "Error");
}


// 20261020 ZJH 原因的第一句：到第一个「：」/「。」/ 换行为止，最多 80 字符（同 MQTT 插件的 brief，取舍 D-l）
inline std::string briefOf(const std::string& strWhy) {
    std::string strOut;   // 20261020 ZJH 结果
    std::size_t i = 0;    // 20261020 ZJH 读到哪
    int nChars = 0;       // 20261020 ZJH 已取的字符数
    while (i < strWhy.size() && nChars < 80) {
        const unsigned char c = static_cast<unsigned char>(strWhy[i]);
        const std::size_t nLen = c < 0x80 ? 1 : ((c & 0xE0) == 0xC0 ? 2 : ((c & 0xF0) == 0xE0 ? 3 : 4));   // 20261020 ZJH 这个字符几个字节
        const std::string strCh = strWhy.substr(i, nLen);   // 20261020 ZJH 这个字符
        if (strCh == "\xEF\xBC\x9A" || strCh == "\xE3\x80\x82" || strCh == "\n" || strCh == "\r") break;   // 20261020 ZJH 「：」「。」换行
        strOut += strCh;
        i += nLen;
        ++nChars;
    }
    return strOut;
}

// 20261020 ZJH 一个 JSON 值原样写回（结果的值：数照原文、串转义、数组逐个）
inline std::string rawJson(const kit::JsonValue& v) {
    switch (v.type()) {
        case kit::JsonValue::Type::String: return kit::jsonQuote(v.toStr());
        case kit::JsonValue::Type::Number: return v.numberText();
        case kit::JsonValue::Type::Bool: return v.toBool() ? "true" : "false";
        case kit::JsonValue::Type::Array: {
            std::string s = "[";   // 20261020 ZJH 结果
            for (std::size_t i = 0; i < v.size(); ++i) s += (i ? "," : "") + rawJson(v.at(i));
            return s + "]";
        }
        default: return "null";   // 20261020 ZJH null / 对象（结果值不会是对象）
    }
}

// 20261020 ZJH 一条 VisionError
inline std::string errorJson(unsigned long long nId, long long nCode, const std::string& strCause, unsigned long long nActionId, const std::string& strWhy) {
    return kit::JsonObjectWriter()
        .num("error_id", static_cast<long long>(nId))
        .str("severity", severityOfCode(nCode))
        .str("component", componentOfCode(nCode))
        .num("code", nCode < 0 ? 0 : nCode)
        .raw("cause", strCause.empty() ? std::string("null") : kit::jsonQuote(strCause))
        .raw("action_id", nActionId > 0 ? std::to_string(nActionId) : std::string("null"))
        .str("brief", briefOf(strWhy))
        .str("message", strWhy)
        .text();
}

// 20261020 ZJH 串或 null（空串写 null：照 MERLIC，没给就是 null）
inline std::string strOrNull(const std::string& s) { return s.empty() ? std::string("null") : kit::jsonQuote(s); }

// 20261020 ZJH Q15f-P1（设计 2026-10-20-quartz-q15f-save-results-design R6）：宿主结果记录的 timing → MERLIC 的 ProcessingTimes；没有计时 = null
inline std::string processingTimesJson(const kit::JsonValue& t) {
    if (!t.isObject()) return "null";   // 20261020 ZJH 没有计时（超时补的、旧宿主）：同原来写 null
    return kit::JsonObjectWriter()
        .raw("execution_start_date_rfc3339", rawJson(t["execStart"]))   // 20261020 ZJH 执行开始（RFC 3339 串）
        .raw("execution_end_date_rfc3339", rawJson(t["execEnd"]))       // 20261020 ZJH 执行结束
        .raw("acquisition_duration_ms", rawJson(t["acqMs"]))            // 20261020 ZJH 采集耗时（毫秒，数照原文）
        .raw("processing_duration_ms", rawJson(t["procMs"]))            // 20261020 ZJH 处理耗时
        .text();   // 20261020 ZJH 交回紧凑 JSON
}

// 20261020 ZJH 一条结果记录（宿主 RESULT_READY 的全文）→ MERLIC 的 VisionResult（取舍 E-f：无效的不写、多值写数组；同名的第二个起加 #2、#3）
inline std::string visionResultJson(const kit::JsonValue& rec) {
    kit::JsonObjectWriter content;        // 20261020 ZJH content 对象
    std::vector<std::string> vecNames;    // 20261020 ZJH 已经写过的名字
    const kit::JsonValue& arr = rec["values"];
    for (std::size_t i = 0; i < arr.size(); ++i) {
        const kit::JsonValue& e = arr.at(i);   // 20261020 ZJH 一个开放结果
        if (!e["valid"].toBool()) continue;    // 20261020 ZJH 无效：不写这个键
        // 20261020 ZJH Q15e 评审 A-M8 / B-M8：有效但值是 null（NaN / ±Inf 被宿主写成 null、空值）同样不写——MERLIC 的 content 只收标量
        if (!e.has("values") && e["value"].isNull()) continue;
        std::string strName = e["name"].toStr();   // 20261020 ZJH 键
        int nDup = 1;   // 20261020 ZJH 同名第几个
        while (std::find(vecNames.begin(), vecNames.end(), strName) != vecNames.end()) strName = e["name"].toStr() + "#" + std::to_string(++nDup);
        vecNames.push_back(strName);
        content.raw(strName, e.has("values") ? rawJson(e["values"]) : rawJson(e["value"]));
    }
    return kit::JsonObjectWriter()
        .num("result_id", rec["resultId"].toInt(0))
        .num("recipe_id", rec["recipeNo"].toInt(0))
        .num("job_id", rec["jobId"].toInt(0))
        .str("result_state", rec["state"].toStr())
        .raw("meas_id", strOrNull(rec["measId"].toStr()))
        .raw("part_id", strOrNull(rec["partId"].toStr()))
        .raw("processing_times", processingTimesJson(rec["timing"]))   // 20261020 ZJH Q15f-P1：每件计时（没有 = null）
        .raw("creation_date_rfc3339", rawJson(rec["timestamp"]))
        .raw("content", content.text())
        .raw("data_components", "{}")      // 20261020 ZJH 图像不做（取舍 E-g）
        .text();
}

// 20261020 ZJH 一个作业 → MERLIC 的 Job
inline std::string jobJson(long long nJob, long long nRecipe, bool bContinuous, bool bFinished, const std::string& strMeas, const std::string& strPart) {
    return kit::JsonObjectWriter()
        .num("job_id", nJob)
        .num("recipe_id", nRecipe)
        .str("status", bFinished ? "Finished" : "Executing")
        .str("job_type", bContinuous ? "ContinuousJob" : "SingleJob")
        .raw("parameters", "[]")   // 20261020 ZJH 迭代参数覆盖不做（同 Q15d D-e）
        .raw("meas_id", strOrNull(strMeas))
        .raw("part_id", strOrNull(strPart))
        .text();
}

// ===========================================================================
// 20261020 ZJH 模型：五个库 + 事件 → 库 + 请求 → 应答
// ===========================================================================
class Model {
public:
    // 20261020 ZJH 换会话：清空五个库、按参数设容量、号从 1 起
    void reset(const Settings& s, std::string strSession) {
        const std::size_t nMb = 1024 * 1024;   // 20261020 ZJH 一 MB
        m_actions.configure(kFixedStoreBytes, s.nRetainPercent);
        m_jobs.configure(kFixedStoreBytes, s.nRetainPercent);
        m_events.configure(static_cast<std::size_t>(s.nEventMb) * nMb, s.nRetainPercent);
        m_results.configure(static_cast<std::size_t>(s.nResultMb) * nMb, s.nRetainPercent);
        m_errors.configure(static_cast<std::size_t>(s.nErrorMb) * nMb, s.nRetainPercent);
        m_actions.clear();
        m_jobs.clear();
        m_events.clear();
        m_results.clear();
        m_errors.clear();
        m_setExecuting.clear();
        m_nNextAction = 1;
        m_nNextEvent = 1;
        m_nNextError = 1;
        m_strModelState.clear();
        m_lastEventError = EventError();
        m_strSession = std::move(strSession);
    }
    const std::string& session() const { return m_strSession; }

    // 20261020 ZJH Q15e 评审 A-M2 / B-M10：起实例时按宿主快照对齐（ABI：新起的实例不补发当前状态）——状态（接管 = FrontendAccess）作 StateChanged 的 from；
    // 正在跑的作业先放一条 Executing（测量号 / 零件号起来之前就给了，不知道：null）
    void seed(const std::string& strStatusJson) {
        kit::JsonValue st;   // 20261020 ZJH 快照
        if (!kit::parseJson(strStatusJson, &st) || !st.isObject()) return;
        const std::string strState = st["state"].toStr();   // 20261020 ZJH 宿主的状态
        m_strModelState = st["takenOver"].toBool() ? std::string("FrontendAccess") : strState;
        const long long nJob = st["jobId"].toInt(0);   // 20261020 ZJH 作业号
        if ((strState == "SingleExecution" || strState == "ContinuousExecution") && nJob > 0) {
            const long long nRecipe = st["recipeNo"].toInt(0);
            m_jobs.put(rs::Entry{static_cast<unsigned long long>(nJob), nRecipe, nJob, jobJson(nJob, nRecipe, strState == "ContinuousExecution", false, std::string(), std::string())});
            m_setExecuting.insert(nJob);
        }
    }

    // 20261020 ZJH 一个宿主事件进库（R4）
    void onEvent(int nType, const kit::JsonValue& ev) {
        switch (nType) {
            case QUARTZ_COMM_EVENT_STATE_CHANGED: {
                const std::string strTo = ev["to"].toStr();   // 20261020 ZJH 宿主的新状态
                const std::string strNew = ev["takenOver"].toBool() ? std::string("FrontendAccess") : strTo;   // 20261020 ZJH MERLIC 的新状态（接管 = FrontendAccess）
                // 20261020 ZJH 不在运行中了：在跑的作业都算结束（停机 / 出错时宿主不发 Ready）
                if (strTo != "SingleExecution" && strTo != "ContinuousExecution") finishAllJobs();
                if (strNew == m_strModelState) break;   // 20261020 ZJH 只变了忙 / 状态码：不算状态变化
                const std::string strFrom = m_strModelState.empty() ? ev["from"].toStr() : m_strModelState;   // 20261020 ZJH 起来后第一次用宿主给的 from
                m_strModelState = strNew;
                addEvent(kit::JsonObjectWriter().str("kind", "StateChanged").str("from", strFrom).str("to", strNew).raw("action_cause", "null").text(), -1, -1);
                break;
            }
            case QUARTZ_COMM_EVENT_READY: {
                const long long nJob = ev["jobId"].toInt(0);   // 20261020 ZJH 刚结束的作业（0 = 不是作业结束）
                // 20261020 ZJH Q15e 评审 B-I2：照 MERLIC 只在作业结束时记 Ready（规格的 job_id 是必填整数）；开机 / 复位 / 准备配方之后进就绪不记
                if (nJob <= 0) break;
                finishJob(nJob);
                addEvent(kit::JsonObjectWriter().str("kind", "Ready").num("job_id", nJob).text(), -1, nJob);
                break;
            }
            case QUARTZ_COMM_EVENT_RECIPE_PREPARED:
            case QUARTZ_COMM_EVENT_RECIPE_UNPREPARED: {
                const long long nRecipe = ev["recipeNo"].toInt(0);   // 20261020 ZJH 配方号
                addEvent(kit::JsonObjectWriter().str("kind", nType == QUARTZ_COMM_EVENT_RECIPE_PREPARED ? "RecipePrepared" : "RecipeUnprepared").num("recipe_id", nRecipe).text(), nRecipe, -1);
                break;
            }
            case QUARTZ_COMM_EVENT_JOB_STARTED: {
                const long long nJob = ev["jobId"].toInt(0);         // 20261020 ZJH 作业号
                const long long nRecipe = ev["recipeNo"].toInt(0);   // 20261020 ZJH 配方号
                m_jobs.put(rs::Entry{static_cast<unsigned long long>(nJob), nRecipe, nJob, jobJson(nJob, nRecipe, ev["continuous"].toBool(), false, ev["measId"].toStr(), ev["partId"].toStr())});
                m_setExecuting.insert(nJob);
                addEvent(kit::JsonObjectWriter().str("kind", "JobStarted").num("job_id", nJob).text(), nRecipe, nJob);
                break;
            }
            case QUARTZ_COMM_EVENT_RESULT_READY: {
                const long long nResult = ev["resultId"].toInt(0);   // 20261020 ZJH 结果号
                const long long nRecipe = ev["recipeNo"].toInt(0);
                const long long nJob = ev["jobId"].toInt(0);
                m_results.put(rs::Entry{static_cast<unsigned long long>(nResult), nRecipe, nJob, visionResultJson(ev)});
                addEvent(kit::JsonObjectWriter().str("kind", "ResultReady").num("result_id", nResult).text(), nRecipe, nJob);
                break;
            }
            case QUARTZ_COMM_EVENT_ERROR: {
                const long long nCode = ev["code"].toInt(0);   // 20261020 ZJH 码
                const std::string strWhy = ev["why"].toStr();  // 20261020 ZJH 原因
                const unsigned long long nId = addError(nCode, std::string(), 0, strWhy);
                // 20261020 ZJH Q15e 评审 A-M3 / B-I6：插件发的动作把产线弄进出错态时，宿主先发 Error（source = Plugin）、再发 ActionDone 失败——
                // 记下这一条，紧跟着的同码同原因的 ActionDone 失败认领它（补上 cause / action_id），不再另记一条
                m_lastEventError = EventError{nId, nCode, strWhy, ev["source"].toStr() == "Plugin"};
                break;
            }
            case QUARTZ_COMM_EVENT_ACTION_DONE:
                onActionDone(ev);
                break;
            default: break;   // 20261020 ZJH RecipesChanged（配方表查询时现取）、Shutdown、认不出的
        }
    }

    // 20261020 ZJH 一个请求 → 应答（bControl = 实例有控制权限；bServeWebApp = 发内置网页）
    Reply handle(const rh::Request& req, const HostPort& host, bool bControl, bool bServeWebApp) {
        const bool bGet = req.strMethod == "GET" || req.strMethod == "HEAD";   // 20261020 ZJH 查询（HEAD 同 GET）
        const bool bPost = req.strMethod == "POST";
        const std::string& p = req.strPath;   // 20261020 ZJH 路径
        // 20261020 ZJH Q15e 评审 A-I1（DNS 重绑定）：Host 只认 IPv4 字面量或 localhost（端口可有可无）；HTTP/1.1 缺 Host 回 400（RFC 9112 3.2）
        const std::string strHost = req.header("host");   // 20261020 ZJH Host 头
        if (strHost.empty() && req.nMinor == 1) return apiError(400, "BadRequest", "missing Host header");
        if (!strHost.empty() && !hostAllowed(strHost)) return apiError(421, "BadRequest", "unexpected Host header; use the IPv4 address or localhost");
        // 20261020 ZJH Q15e 评审 A-I1（跨站请求伪造）：浏览器标了跨站的一律拒（同站的内置网页是 same-origin）
        if (req.header("sec-fetch-site") == "cross-site") return apiError(403, "Generic", "cross-site requests are refused");
        // 20261020 ZJH 内置网页与 OpenAPI（取舍 E-h）
        if (p == "/" || p == "/index.html") {
            if (!bServeWebApp) return apiError(404, "NotFound", "the built-in web app is switched off");
            if (!bGet) return methodNotAllowed("GET, HEAD");
            Reply r;
            r.strContentType = "text/html; charset=utf-8";
            r.strBody = restassets::webAppHtml();
            r.strExtraHeaders = "\r\nX-Frame-Options: DENY\r\nContent-Security-Policy: frame-ancestors 'none'";   // 20261020 ZJH Q15e 评审 A-M7：不许别的页面套住它（点击劫持）
            return r;
        }
        // 20261020 ZJH Q15e 评审 B-I3：规格是生成的 JSON（JSON 也是合法 YAML：两个名字发同一份）
        if (p == "/api/v1/openapi.json" || p == "/api/v1/openapi.yaml") {
            if (!bGet) return methodNotAllowed("GET, HEAD");
            Reply r;
            r.strContentType = p.back() == 'n' ? std::string(kJson) : std::string("application/yaml; charset=utf-8");
            r.strBody = restassets::openApiJson();
            return r;
        }
        if (p.compare(0, 8, "/api/v1/") != 0) return apiError(404, "NotFound", "no such endpoint: " + p);
        const std::vector<std::string> seg = split(p.substr(8));   // 20261020 ZJH /api/v1/ 之后按 / 切
        for (const std::string& s : seg) {   // 20261020 ZJH 有空段（结尾多一个 /、中间 //）：没有这个端点
            if (s.empty()) return apiError(404, "NotFound", "no such endpoint: " + p);
        }
        // 20261020 ZJH 状态机
        if (seg.size() == 1 && seg[0] == "state_machine") return bGet ? getStateMachine(host) : methodNotAllowed("GET, HEAD");
        if (seg.size() == 2 && seg[0] == "state_machine" && seg[1] == "actions") return bPost ? postAction(req, host, bControl, false) : methodNotAllowed("POST");
        if (seg.size() == 4 && (seg[0] == "state_machine" || seg[0] == "recipes") && seg[1] == "actions" && seg[3] == "status") {
            if (!bGet) return methodNotAllowed("GET, HEAD");
            unsigned long long nId = 0;   // 20261020 ZJH 动作号
            if (!idOf(seg[2], &nId)) return badId("action_id");
            return getActionStatus(nId);
        }
        // 20261020 ZJH 配方
        if (seg.size() == 1 && seg[0] == "recipes") return bGet ? getRecipes(host) : methodNotAllowed("GET, HEAD");
        if (seg.size() == 2 && seg[0] == "recipes" && seg[1] == "actions") return bPost ? postAction(req, host, bControl, true) : methodNotAllowed("POST");
        if (seg.size() == 3 && seg[0] == "recipes" && (seg[2] == "jobs" || seg[2] == "results")) {
            if (!bGet) return methodNotAllowed("GET, HEAD");
            unsigned long long nRecipe = 0;   // 20261020 ZJH 配方号
            if (!idOf(seg[1], &nRecipe)) return badId("recipe_id");
            const long long nR = static_cast<long long>(nRecipe);
            rs::Store& store = seg[2] == "jobs" ? m_jobs : m_results;   // 20261020 ZJH 查哪个库
            if (!recipeKnown(host, nR) && !(nR == 0 && zeroRecipeActive(host)) && !store.any([nR](const rs::Entry& e) { return e.nRecipe == nR; })) return apiError(404, "NotFound", "no recipe with id " + seg[1]);
            return pageOf(req, store, [nR](const rs::Entry& e) { return e.nRecipe == nR; });
        }
        // 20261020 ZJH 作业
        if (seg.size() == 1 && seg[0] == "jobs") return bGet ? pageOf(req, m_jobs, keepAll) : methodNotAllowed("GET, HEAD");
        if (seg.size() >= 2 && seg.size() <= 3 && seg[0] == "jobs" && (seg.size() == 2 || seg[2] == "results")) {
            if (!bGet) return methodNotAllowed("GET, HEAD");
            unsigned long long nJob = 0;   // 20261020 ZJH 作业号
            if (!idOf(seg[1], &nJob)) return badId("job_id");
            const long long nJ = static_cast<long long>(nJob);
            if (seg.size() == 2) return single(m_jobs, nJob, "job");
            if (!m_jobs.find(nJob) && !m_results.any([nJ](const rs::Entry& e) { return e.nJob == nJ; })) return apiError(404, "NotFound", "no job with id " + seg[1]);
            return pageOf(req, m_results, [nJ](const rs::Entry& e) { return e.nJob == nJ; });
        }
        // 20261020 ZJH 事件、错误
        if (seg.size() == 1 && (seg[0] == "events" || seg[0] == "errors")) return bGet ? pageOf(req, seg[0] == "events" ? m_events : m_errors, keepAll) : methodNotAllowed("GET, HEAD");
        if (seg.size() == 2 && (seg[0] == "events" || seg[0] == "errors")) {
            if (!bGet) return methodNotAllowed("GET, HEAD");
            unsigned long long nId = 0;   // 20261020 ZJH 号
            if (!idOf(seg[1], &nId)) return badId(seg[0] == "events" ? "event_id" : "error_id");
            return single(seg[0] == "events" ? m_events : m_errors, nId, seg[0] == "events" ? "event" : "error");
        }
        // 20261020 ZJH 结果
        if (seg.size() == 1 && seg[0] == "results") return bGet ? pageOf(req, m_results, keepAll) : methodNotAllowed("GET, HEAD");
        if (seg.size() == 2 && seg[0] == "results") {
            if (!bGet) return methodNotAllowed("GET, HEAD");
            unsigned long long nId = 0;   // 20261020 ZJH 结果号
            if (!idOf(seg[1], &nId)) return badId("result_id");
            return single(m_results, nId, "result");
        }
        if (seg.size() == 4 && seg[0] == "results" && seg[2] == "data") {   // 20261020 ZJH 图像（取舍 E-g）
            if (!bGet) return methodNotAllowed("GET, HEAD");
            return apiError(404, "NotFound", "image results are not supported by Quartz");
        }
        return apiError(404, "NotFound", "no such endpoint: " + p);
    }

    // 20261020 ZJH 开始作业的 POST 挂起后，到点（或有结论）时的应答体：{action_id, job_id}
    std::string recipeActionReply(unsigned long long nActionId) const {
        long long nJob = -1;   // 20261020 ZJH 作业号（-1 = 还没有）
        if (const rs::Entry* e = m_actions.find(nActionId)) {
            kit::JsonValue v;
            if (kit::parseJson(e->strJson, &v)) nJob = v["job_id"].isNumber() ? v["job_id"].toInt(-1) : -1;
        }
        return kit::JsonObjectWriter().num("action_id", static_cast<long long>(nActionId)).raw("job_id", nJob > 0 ? std::to_string(nJob) : std::string("null")).text();
    }
    // 20261020 ZJH 这个动作有结论了没有（Succeeded / Failed）；找不到算有（不再等）
    bool actionSettled(unsigned long long nActionId) const {
        const rs::Entry* e = m_actions.find(nActionId);
        if (!e) return true;
        kit::JsonValue v;
        return !kit::parseJson(e->strJson, &v) || v["status"].toStr() != "Pending";
    }

    // 20261020 ZJH 用例看库用
    const rs::Store& results() const { return m_results; }
    const rs::Store& events() const { return m_events; }
    const rs::Store& errors() const { return m_errors; }
    const rs::Store& jobs() const { return m_jobs; }
    const rs::Store& actions() const { return m_actions; }

private:
    static bool keepAll(const rs::Entry&) { return true; }

    // 20261020 ZJH Host 头：IPv4 字面量或 localhost，后面可以跟 :端口
    static bool hostAllowed(const std::string& strHost) {
        std::string strName = strHost;   // 20261020 ZJH 去掉端口的主机名
        const std::size_t nColon = strName.rfind(':');
        if (nColon != std::string::npos) {
            const std::string strPort = strName.substr(nColon + 1);   // 20261020 ZJH 端口
            if (strPort.empty() || strPort.size() > 5 || strPort.find_first_not_of("0123456789") != std::string::npos) return false;
            strName = strName.substr(0, nColon);
        }
        return isIpv4(strName) || rh::lowerAscii(strName) == "localhost";
    }

    // 20261020 ZJH Q15e 评审 B-I1：就绪 / 运行中、准备着的号是 0（方案不在方案库、没接换型管理器）——对外当成「0 号配方准备着」
    static bool zeroRecipeActive(const HostPort& host) {
        kit::JsonValue st;   // 20261020 ZJH 快照
        if (!host.fnStatus || !kit::parseJson(host.fnStatus(), &st) || !st.isObject()) return false;
        const std::string strState = st["state"].toStr();
        return st["recipeNo"].toInt(-1) == 0 && (strState == "Ready" || strState == "SingleExecution" || strState == "ContinuousExecution");
    }

    // 20261020 ZJH 路径按 / 切（空段也算一段：/api/v1/results/ → ["results", ""]，走不到任何端点 → 404）
    static std::vector<std::string> split(const std::string& s) {
        std::vector<std::string> vecOut;   // 20261020 ZJH 结果
        std::size_t nPos = 0;
        for (;;) {
            const std::size_t nSlash = s.find('/', nPos);
            vecOut.push_back(s.substr(nPos, nSlash == std::string::npos ? std::string::npos : nSlash - nPos));
            if (nSlash == std::string::npos) break;
            nPos = nSlash + 1;
        }
        return vecOut;
    }
    // 20261020 ZJH 路径里的号：非负十进制整数（最多 18 位）
    static bool idOf(const std::string& s, unsigned long long* pOut) {
        if (s.empty() || s.size() > 18) return false;
        unsigned long long n = 0;
        for (const char c : s) {
            if (c < '0' || c > '9') return false;
            n = n * 10 + static_cast<unsigned long long>(c - '0');
        }
        *pOut = n;
        return true;
    }
    static Reply badId(const char* szName) { return apiError(400, "BadRequest", std::string("'") + szName + "' must be a non-negative integer"); }
    static Reply methodNotAllowed(const char* szAllow) {
        Reply r = apiError(405, "BadRequest", std::string("method not allowed; use ") + szAllow);
        r.strExtraHeaders = std::string("\r\nAllow: ") + szAllow;
        return r;
    }

    // 20261020 ZJH 单条（找不到 404）
    static Reply single(const rs::Store& store, unsigned long long nId, const char* szWhat) {
        const rs::Entry* e = store.find(nId);
        if (!e) return apiError(404, "NotFound", std::string("no ") + szWhat + " with id " + std::to_string(nId));
        Reply r;
        r.strBody = e->strJson;
        return r;
    }
    // 20261020 ZJH 分页列表
    template <class Keep>
    static Reply pageOf(const rh::Request& req, const rs::Store& store, Keep fnKeep) {
        rs::PageQuery q;       // 20261020 ZJH 分页参数
        std::string strWhy;    // 20261020 ZJH 不对的原因
        if (!rs::parsePage([&req](const char* szKey, bool* pFound) { return req.query(szKey, pFound); }, &q, &strWhy)) return apiError(400, "BadRequest", strWhy);
        std::string strBody = "[";   // 20261020 ZJH 结果数组
        bool bFirst = true;
        for (const rs::Entry* e : store.page(q, fnKeep)) {
            // 20261020 ZJH Q15e 评审 A-I4：一页最多约 2 MiB（至少一条）——分页本来就允许少于 limit 条，客户端按 after / before 接着翻
            if (!bFirst && strBody.size() + e->strJson.size() > kMaxPageBytes) break;
            if (!bFirst) strBody += ",";
            strBody += e->strJson;
            bFirst = false;
        }
        Reply r;
        r.strBody = strBody + "]";
        return r;
    }

    // 20261020 ZJH 配方表里有没有这个配方号
    static bool recipeKnown(const HostPort& host, long long nRecipe) {
        kit::JsonValue arr;
        if (!host.fnRecipes || !kit::parseJson(host.fnRecipes(), &arr) || !arr.isArray()) return false;
        for (std::size_t i = 0; i < arr.size(); ++i) {
            if (arr.at(i)["recipeNo"].toInt(-1) == nRecipe) return true;
        }
        return false;
    }

    // 20261020 ZJH GET /state_machine：现取宿主快照（取舍 E-c）
    static Reply getStateMachine(const HostPort& host) {
        kit::JsonValue st;   // 20261020 ZJH 快照
        if (!host.fnStatus || !kit::parseJson(host.fnStatus(), &st) || !st.isObject()) return apiError(503, "Generic", "the vision system status is not available");
        const std::string strState = st["state"].toStr();   // 20261020 ZJH 宿主的状态
        const bool bRunning = strState == "SingleExecution" || strState == "ContinuousExecution";   // 20261020 ZJH 有作业在跑
        const bool bActive = bRunning || strState == "Ready";   // 20261020 ZJH 方案装着（就绪或运行中）
        const long long nRecipe = st["recipeNo"].toInt(0);   // 20261020 ZJH 准备着的配方（0 = 没有）
        const long long nJob = st["jobId"].toInt(0);         // 20261020 ZJH 作业号
        Reply r;
        r.strBody = kit::JsonObjectWriter()
                        .str("state", st["takenOver"].toBool() ? std::string("FrontendAccess") : strState)
                        .raw("prepared_recipes", nRecipe > 0 || (nRecipe == 0 && bActive) ? "[" + std::to_string(nRecipe) + "]" : std::string("[]"))   // 20261020 ZJH 评审 B-I1：就绪 / 运行中的 0 号照报
                        .raw("running_job", bRunning && nJob > 0 ? std::to_string(nJob) : std::string("null"))
                        .text();
        return r;
    }

    // 20261020 ZJH GET /recipes
    static Reply getRecipes(const HostPort& host) {
        kit::JsonValue arr;   // 20261020 ZJH 配方表
        if (!host.fnRecipes || !kit::parseJson(host.fnRecipes(), &arr) || !arr.isArray()) return apiError(503, "Generic", "the recipe list is not available");
        std::string strBody = "[";   // 20261020 ZJH 结果
        // 20261020 ZJH Q15e 评审 B-I1：跑的方案不在方案库（准备着的号是 0）：补一行 0 号，照 MERLIC 写的客户端拿 prepared_recipes 里的号能对上
        if (zeroRecipeActive(host)) {
            strBody += kit::JsonObjectWriter().num("recipe_id", 0).str("description", "当前方案（不在方案库）").boolean("is_prepared", true)
                           .raw("acquisition_sequence", "null").raw("inputs", "[]").raw("outputs", "[]").raw("output_data", "[]").text();
            if (arr.size() > 0) strBody += ",";
        }
        for (std::size_t i = 0; i < arr.size(); ++i) {
            const kit::JsonValue& e = arr.at(i);   // 20261020 ZJH 一个配方
            if (i) strBody += ",";
            strBody += kit::JsonObjectWriter()
                           .num("recipe_id", e["recipeNo"].toInt(0))
                           .str("description", e["name"].toStr())
                           .boolean("is_prepared", e["prepared"].toBool())
                           .raw("acquisition_sequence", "null")
                           .raw("inputs", "[]")
                           .raw("outputs", "[]")
                           .raw("output_data", "[]")   // 20261020 ZJH 输入输出清单宿主还没有（同 Q15d D-f）
                           .text();
        }
        Reply r;
        r.strBody = strBody + "]";
        return r;
    }

    // 20261020 ZJH POST /state_machine/actions（bRecipe 假）、/recipes/actions（bRecipe 真）（R5）
    Reply postAction(const rh::Request& req, const HostPort& host, bool bControl, bool bRecipe) {
        if (!bControl) return apiError(403, "Generic", "this REST instance has no control access");
        // 20261020 ZJH Q15e 评审 A-I1：必须是 application/json（不分大小写、忽略 ; charset=…）——浏览器跨站发不出这个类型（要预检，预检的 OPTIONS 一律 405），
        // 挡住「表单 / no-cors fetch 发 text/plain 的 JSON」这类跨站请求伪造
        std::string strType = req.header("content-type");   // 20261020 ZJH 媒体类型
        strType = rh::lowerAscii(rh::trimOws(std::string_view(strType).substr(0, strType.find(';'))));
        if (strType != "application/json") return apiError(415, "BadRequest", "Content-Type must be application/json");
        if (!kit::isValidUtf8(req.strBody)) return apiError(400, "BadRequest", "request body must be UTF-8 JSON");
        kit::JsonValue v;     // 20261020 ZJH 请求体
        std::string strErr;   // 20261020 ZJH 读不出的原因
        if (!kit::parseJson(req.strBody, &v, &strErr) || !v.isObject()) return apiError(400, "BadRequest", "request body must be a JSON object: " + strErr);
        const std::string strAction = v["action"].toStr();   // 20261020 ZJH 动作
        static const char* const s_system[] = {"Halt", "Stop", "Reset", "Abort", "SelectModeAutomatic"};
        static const char* const s_recipe[] = {"PrepareRecipe", "UnprepareRecipe", "StartSingleJob", "StartContinuous"};
        bool bKnown = false;   // 20261020 ZJH 是这个端点的动作
        for (const char* sz : bRecipe ? std::vector<const char*>(std::begin(s_recipe), std::end(s_recipe)) : std::vector<const char*>(std::begin(s_system), std::end(s_system))) bKnown = bKnown || strAction == sz;
        if (!bKnown) return apiError(400, "BadRequest", std::string("'action' must be one of ") + (bRecipe ? "PrepareRecipe, UnprepareRecipe, StartSingleJob, StartContinuous" : "Halt, Stop, Reset, Abort, SelectModeAutomatic"));
        const unsigned long long nId = m_nNextAction;   // 20261020 ZJH 这个动作的号（入队成功才占用）
        kit::JsonObjectWriter w;                        // 20261020 ZJH 宿主动作
        w.str("action", strAction);
        const bool bStart = strAction == "StartSingleJob" || strAction == "StartContinuous";   // 20261020 ZJH 开始作业
        if (bRecipe) {
            const kit::JsonValue& rid = v["recipe_id"];   // 20261020 ZJH 配方号：必填非负整数
            const long long nRecipe = rid.toInt(-1);
            if (!rid.isNumber() || nRecipe < 0 || nRecipe > 2147483647) return apiError(400, "BadRequest", "'recipe_id' must be a non-negative integer");
            w.num("recipeId", nRecipe);   // 20261020 ZJH 宿主在执行那一刻核对（准备 / 卸载 / 开始都核，R10 与 Q15d D-v）
            const kit::JsonValue& params = v["parameters"];   // 20261020 ZJH 迭代参数：数组或不给；非空不支持
            if (v.has("parameters") && !params.isArray() && !params.isNull()) return apiError(400, "BadRequest", "'parameters' must be an array");
            if (params.isArray() && params.size() > 0) return apiError(400, "BadRequest", "iteration parameters are not supported yet; send an empty list");
            for (const char* szKey : {"meas_id", "part_id"}) {   // 20261020 ZJH 串或 null
                const kit::JsonValue& id = v[szKey];
                if (!id.isNull() && !id.isString()) return apiError(400, "BadRequest", std::string("'") + szKey + "' must be a string or null");
                if (bStart && id.isString()) w.str(szKey[0] == 'm' ? "measId" : "partId", id.toStr());
            }
        }
        w.str("userId", "rest:" + std::to_string(nId));   // 20261020 ZJH ActionDone 对回来
        std::string strHostErr;   // 20261020 ZJH 宿主拒的原因
        const int nRc = host.fnQueue ? host.fnQueue(w.text(), &strHostErr) : 4;   // 20261020 ZJH 入队
        if (nRc == 3) return apiError(400, "BadRequest", strHostErr);   // 20261020 ZJH 字段不对
        if (nRc != 0) return apiError(503, "Generic", strHostErr.empty() ? std::string("the vision system did not accept the action") : strHostErr);   // 20261020 ZJH 实例在停 / 宿主退出 / 在途太多
        ++m_nNextAction;
        m_actions.put(rs::Entry{nId, -1, -1, actionJson(strAction, "Pending", std::string(), -1)});
        Reply r;
        if (bRecipe && bStart) {
            r.nWaitAction = nId;   // 20261020 ZJH 等结论再回（取舍 E-e）
            return r;
        }
        r.strBody = bRecipe ? recipeActionReply(nId) : kit::JsonObjectWriter().num("action_id", static_cast<long long>(nId)).text();
        return r;
    }

    // 20261020 ZJH 动作库里的内部 JSON：{action, status, errors: [错误号], job_id}（不直接给外面看；status 端点按它拼）
    static std::string actionJson(const std::string& strAction, const char* szStatus, const std::string& strErrorIds, long long nJob) {
        return kit::JsonObjectWriter()
            .str("action", strAction)
            .str("status", szStatus)
            .raw("errors", "[" + strErrorIds + "]")
            .raw("job_id", nJob > 0 ? std::to_string(nJob) : std::string("null"))
            .text();
    }

    // 20261020 ZJH GET …/actions/{id}/status：{status, errors: [VisionError]}（回收掉的错误不列）
    Reply getActionStatus(unsigned long long nId) const {
        const rs::Entry* e = m_actions.find(nId);
        if (!e) return apiError(404, "NotFound", "no action with id " + std::to_string(nId));
        kit::JsonValue v;   // 20261020 ZJH 内部 JSON
        kit::parseJson(e->strJson, &v);
        std::string strErrors;   // 20261020 ZJH 错误数组的内容
        const kit::JsonValue& ids = v["errors"];
        for (std::size_t i = 0; i < ids.size(); ++i) {
            const rs::Entry* pErr = m_errors.find(static_cast<unsigned long long>(ids.at(i).toInt(0)));
            if (!pErr) continue;
            if (!strErrors.empty()) strErrors += ",";
            strErrors += pErr->strJson;
        }
        Reply r;
        r.strBody = kit::JsonObjectWriter().str("status", v["status"].toStr()).raw("errors", "[" + strErrors + "]").text();
        return r;
    }

    // 20261020 ZJH ActionDone：本插件发的（userId = rest:N）才认；更新动作状态、失败记一条错误、带上作业号
    void onActionDone(const kit::JsonValue& ev) {
        const std::string strUser = ev["userId"].toStr();   // 20261020 ZJH rest:N
        unsigned long long nId = 0;                         // 20261020 ZJH 本插件的动作号
        if (strUser.compare(0, 5, "rest:") != 0 || !idOf(strUser.substr(5), &nId)) return;
        const rs::Entry* e = m_actions.find(nId);   // 20261020 ZJH 可能回收掉了：错误照记（评审 A-M12b），动作不再更新
        kit::JsonValue v;     // 20261020 ZJH 动作的内部 JSON
        std::string strIds;   // 20261020 ZJH 错误号
        if (e) {
            kit::parseJson(e->strJson, &v);
            const kit::JsonValue& ids = v["errors"];
            for (std::size_t i = 0; i < ids.size(); ++i) strIds += (i ? "," : "") + ids.at(i).numberText();
        }
        const bool bOk = ev["ok"].toBool();               // 20261020 ZJH 做成了
        const long long nCode = ev["code"].toInt(0);      // 20261020 ZJH 码（做成了也可能带警告码，如停止超时按中止收尾 0x4112）
        const std::string strWhy = ev["why"].toStr();     // 20261020 ZJH 原因
        const std::string strCause = actionTypeOf(ev["action"].toStr());   // 20261020 ZJH MERLIC 的动作名
        // 20261020 ZJH 失败，或做成了带警告（评审 B-M7：MERLIC 的 errors 本来就收软错误）；做成了的码 0 / 1 是「没有错误」（产线码 kNoError = 1）
        if (!bOk || nCode > 1) {
            unsigned long long nErr = 0;   // 20261020 ZJH 这一条错误的号
            const bool bClaim = !bOk && m_lastEventError.bOpen && m_lastEventError.nCode == nCode && m_lastEventError.strWhy == strWhy && m_lastEventError.nId + 1 == m_nNextError;
            if (bClaim) {   // 20261020 ZJH 紧跟着的同一次失败：认领宿主刚发的那条 Error（评审 A-M3 / B-I6）
                nErr = m_lastEventError.nId;
                m_errors.put(rs::Entry{nErr, -1, -1, errorJson(nErr, nCode, strCause, nId, strWhy)});
                m_lastEventError.bOpen = false;
            } else {
                nErr = addError(nCode, strCause, nId, strWhy);
            }
            strIds += (strIds.empty() ? "" : ",") + std::to_string(nErr);
        }
        if (!e) return;
        const long long nJob = ev["jobId"].toInt(0);   // 20261020 ZJH 这个动作起的作业
        m_actions.put(rs::Entry{nId, -1, -1, actionJson(v["action"].toStr(), bOk ? "Succeeded" : "Failed", strIds, nJob)});
    }

    // 20261020 ZJH 记一条错误（+ Error 事件；组件与严重级按码，评审 A-M3 / B-I6 / B-M7）；返回错误号
    unsigned long long addError(long long nCode, const std::string& strCause, unsigned long long nActionId, const std::string& strWhy) {
        const unsigned long long nId = m_nNextError++;   // 20261020 ZJH 错误号
        m_errors.put(rs::Entry{nId, -1, -1, errorJson(nId, nCode, strCause, nActionId, strWhy)});
        addEvent(kit::JsonObjectWriter().str("kind", "Error").num("error_id", static_cast<long long>(nId)).text(), -1, -1);
        return nId;
    }

    // 20261020 ZJH 记一个事件（cause 一律视觉系统、没有动作号：取舍 E-d）
    void addEvent(const std::string& strData, long long nRecipe, long long nJob) {
        const unsigned long long nId = m_nNextEvent++;   // 20261020 ZJH 事件号
        m_events.put(rs::Entry{nId, nRecipe, nJob,
                               kit::JsonObjectWriter()
                                   .num("event_id", static_cast<long long>(nId))
                                   .raw("data", strData)
                                   .raw("cause", R"({"action_id":null,"origin":{"kind":"VisionSystem","origin_id":null}})")
                                   .text()});
    }

    // 20261020 ZJH 一个作业结束（库里改成 Finished）
    void finishJob(long long nJob) {
        m_setExecuting.erase(nJob);
        const rs::Entry* e = m_jobs.find(static_cast<unsigned long long>(nJob));
        if (!e) return;
        kit::JsonValue v;
        if (!kit::parseJson(e->strJson, &v) || v["status"].toStr() == "Finished") return;
        const long long nRecipe = v["recipe_id"].toInt(0);
        m_jobs.put(rs::Entry{e->nId, e->nRecipe, e->nJob, jobJson(nJob, nRecipe, v["job_type"].toStr() == "ContinuousJob", true, v["meas_id"].toStr(), v["part_id"].toStr())});
    }
    void finishAllJobs() {
        const std::set<long long> setCopy = m_setExecuting;   // 20261020 ZJH finishJob 会改集合
        for (const long long n : setCopy) finishJob(n);
    }

    rs::Store m_actions;   // 20261020 ZJH 动作（内部 JSON）
    rs::Store m_jobs;      // 20261020 ZJH 作业（Job JSON）
    rs::Store m_events;    // 20261020 ZJH 事件（Event JSON）
    rs::Store m_results;   // 20261020 ZJH 结果（VisionResult JSON）
    rs::Store m_errors;    // 20261020 ZJH 错误（VisionError JSON）
    std::set<long long> m_setExecuting;   // 20261020 ZJH 还在跑的作业号
    unsigned long long m_nNextAction = 1;   // 20261020 ZJH 下一个动作号
    unsigned long long m_nNextEvent = 1;    // 20261020 ZJH 下一个事件号
    unsigned long long m_nNextError = 1;    // 20261020 ZJH 下一个错误号
    std::string m_strModelState;            // 20261020 ZJH 上一次记的状态（StateChanged 的 from）
    // 20261020 ZJH 最近一条从 Error 事件记的错误（等紧跟着的 ActionDone 失败认领，评审 A-M3 / B-I6）
    struct EventError {
        unsigned long long nId = 0;     // 20261020 ZJH 错误号
        long long          nCode = 0;   // 20261020 ZJH 码
        std::string        strWhy;      // 20261020 ZJH 原因
        bool               bOpen = false;   // 20261020 ZJH 还能被认领（插件发的命令引起的、没认领过）
    } m_lastEventError;
    std::string m_strSession;               // 20261020 ZJH 事件会话号
};

}   // namespace quartz::restapi
