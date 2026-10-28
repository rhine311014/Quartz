#pragma once
// 20261020 ZJH Q15d-P2（设计 docs/superpowers/specs/2026-10-20-quartz-q15d-mqtt-design.md R4–R9，取舍 D-c…D-m）：MQTT 插件的纯逻辑。
// 不碰套接字、不碰宿主表：参数声明、校验、设置；MERLIC 形状的动作 JSON → 宿主动作 JSON；宿主的状态 / 配方 / 结果 / 错误 → 主题与载荷（照 MERLIC MQTT 插件的主题表与 JSON 形状）。
// 插件（Mqtt.cpp）与用例共用（header-only）。页面上的参数标题、校验消息是中文（同 Q15c 取舍 C-g）；主题与 JSON 的键照 MERLIC（英文）
#include "CommAbi.h"
#include "CommPluginKit.h"

#include <cstddef>
#include <deque>      // 20261021 ZJH HC13-P5：断线补发缓冲
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace quartz::mqttplugin {

namespace kit = quartz::commkit;

// ===========================================================================
// 20261020 ZJH 设置
// ===========================================================================
struct Settings {
    std::string strHost = "localhost";   // 20261020 ZJH broker 地址（IPv4 / localhost）
    int         nPort = 1883;            // 20261020 ZJH broker 端口
    std::string strClientId;             // 20261020 ZJH 客户端 ID（空 = quartz-<计算机名>-<实例编号>，取舍 D-m / D-q）
    int         nKeepAliveSec = 30;      // 20261020 ZJH 保活秒数
    double      dReconnectSec = 2.0;     // 20261020 ZJH 重连间隔
    bool        bAuth = false;           // 20261020 ZJH 用户名 / 密码认证
    std::string strUser;                 // 20261020 ZJH 用户名
    std::string strPassword;             // 20261020 ZJH 密码
    std::string strPrefix = "quartz";    // 20261020 ZJH 主题前缀（取舍 D-h）
    bool        bCompactJson = true;     // 20261020 ZJH 紧凑 JSON
    int         nJsonIndent = 2;         // 20261020 ZJH 不紧凑时的缩进
    bool        bPublishErrors = true;   // 20261020 ZJH 发错误
    bool        bPublishRecipes = true;  // 20261020 ZJH 发配方数据
    bool        bPublishResults = true;  // 20261020 ZJH 发结果
    int         nQosStatus = 1;          // 20261020 ZJH 状态的 QoS
    int         nQosErrors = 2;          // 20261020 ZJH 错误的 QoS
    int         nQosRecipes = 2;         // 20261020 ZJH 配方的 QoS
    int         nQosResults = 0;         // 20261020 ZJH 结果的 QoS
    // 20261021 ZJH HC13-P5（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R5-3）：断线期间最多攒几条结果、连上后补发（0 = 不补，照 MERLIC）。
    // 只补 result 整条（content/{i}/value 是「当前值」主题，补了只是闪一遍旧值）；错误不补（那是当时的状态）。取舍 D-o 的后续：MES 靠 MQTT 收结果时断网就是丢件
    int         nOfflineResults = 1000;
};

// 20261021 ZJH HC13-P5：断线补发结果的有界缓冲（纯逻辑，用例可测）。满了丢最旧并计数（这一段断线只警告一次由调用方管）。
// 评审 A-I5 / B-I8：另有字节上限（载荷大的结果按条数攒会吃掉几百 MB 宿主内存）；断线时在途 / 排队的那批比缓冲里的更早，按原先后插到最前
struct OfflineResults {
    static constexpr std::size_t kMaxBytes = 64u * 1024u * 1024u;   // 20261021 ZJH 字节上限 64 MiB（主题 + 载荷）
    std::size_t nCap = 0;                                       // 20261021 ZJH 最多几条（0 = 不攒）
    std::deque<std::pair<std::string, std::string>> deq;        // 20261021 ZJH (主题, 载荷)，按先后
    std::size_t nBytes = 0;                                     // 20261021 ZJH 此刻攒着的字节数
    unsigned long long nDropped = 0;                            // 20261021 ZJH 这一段断线里因满了丢掉的
    // 20261021 ZJH 攒一条（最新的，排到最后）；不攒（上限 0）返回假。满了（条数或字节）丢最旧——最新的结果更要紧
    bool push(const std::string& strTopic, const std::string& strPayload) {
        if (nCap == 0) return false;
        const std::size_t nLen = strTopic.size() + strPayload.size();   // 20261021 ZJH 这一条的字节
        while (!deq.empty() && (deq.size() >= nCap || nBytes + nLen > kMaxBytes)) { nBytes -= deq.front().first.size() + deq.front().second.size(); deq.pop_front(); ++nDropped; }
        deq.emplace_back(strTopic, strPayload);
        nBytes += nLen;
        return true;
    }
    // 20261021 ZJH 插一条到最前（比缓冲里的都早：断线那一刻还在途 / 排队的）。满了的话它就是最旧的那一条：不收、计数
    bool pushFront(const std::string& strTopic, const std::string& strPayload) {
        if (nCap == 0) return false;
        const std::size_t nLen = strTopic.size() + strPayload.size();
        if (deq.size() >= nCap || nBytes + nLen > kMaxBytes) { ++nDropped; return true; }   // 20261021 ZJH 收下了（按「满了丢最旧」丢的正是它）
        deq.emplace_front(strTopic, strPayload);
        nBytes += nLen;
        return true;
    }
    // 20261021 ZJH 取最前一条（补发）
    std::pair<std::string, std::string> popFront() {
        std::pair<std::string, std::string> pr = std::move(deq.front());
        deq.pop_front();
        nBytes -= pr.first.size() + pr.second.size();
        return pr;
    }
    void clear() { deq.clear(); nBytes = 0; nDropped = 0; }
};

// 20261021 ZJH HC13-P5：这是不是一条结果整条的主题（…/recipes/<号>/result）——断线时在途 / 排队的消息里只有它们进补发缓冲
inline bool isResultTopic(std::string_view strTopic) {
    constexpr std::string_view kTail = "/result";
    return strTopic.size() > kTail.size() && strTopic.substr(strTopic.size() - kTail.size()) == kTail;
}

// 20261020 ZJH QoS 参数（枚举值是数 0 / 1 / 2）钳到 0–2
inline int qosOf(const kit::InstanceConfig& cfg, std::string_view key, int nDef) {
    const long long n = cfg.paramInt(key, nDef);
    return n < 0 ? 0 : (n > 2 ? 2 : static_cast<int>(n));
}

// 20261020 ZJH strMachine = 本机计算机名（插件取，用例给）：缺省客户端 ID 带上它，两台 Quartz 共用一个 broker 不撞（评审 A-I3）
inline Settings settingsOf(const kit::InstanceConfig& cfg, const std::string& strMachine = std::string()) {
    Settings s;   // 20261020 ZJH 结果
    s.strHost = cfg.paramStr("hostname", "localhost");
    s.nPort = static_cast<int>(cfg.paramInt("port", 1883));
    s.strClientId = cfg.paramStr("clientId");
    if (s.strClientId.empty()) s.strClientId = "quartz-" + (strMachine.empty() ? std::string() : strMachine + "-") + std::to_string(cfg.nId);   // 20261020 ZJH 缺省（取舍 D-q）
    s.nKeepAliveSec = static_cast<int>(cfg.paramInt("keepAliveSec", 30));
    s.dReconnectSec = cfg.paramReal("reconnectSec", 2.0);
    s.bAuth = cfg.paramBool("auth");
    s.strUser = cfg.paramStr("username");
    s.strPassword = cfg.paramStr("password");
    s.strPrefix = cfg.paramStr("topicPrefix", "quartz");
    s.bCompactJson = cfg.paramBool("compactJson", true);
    s.nJsonIndent = static_cast<int>(cfg.paramInt("jsonIndent", 2));
    s.bPublishErrors = cfg.paramBool("publishErrors", true);
    s.bPublishRecipes = cfg.paramBool("publishRecipes", true);
    s.bPublishResults = cfg.paramBool("publishResults", true);
    s.nQosStatus = qosOf(cfg, "qosStatus", 1);
    s.nQosErrors = qosOf(cfg, "qosErrors", 2);
    s.nQosRecipes = qosOf(cfg, "qosRecipes", 2);
    s.nQosResults = qosOf(cfg, "qosResults", 0);
    const long long nOffline = cfg.paramInt("offlineResults", 1000);   // 20261021 ZJH HC13-P5：断线补发条数
    s.nOfflineResults = nOffline < 0 ? 0 : (nOffline > 100000 ? 100000 : static_cast<int>(nOffline));   // 20261021 ZJH 钳到 [0, 100000]
    return s;
}

// 20261020 ZJH 参数声明（类别照 MERLIC：连接 / 认证 / 主题与消息 / QoS）
inline const char* paramSpecsJson() {
    return R"([{"key":"hostname","title":"Broker 地址","category":"MQTT 连接","type":"text","default":"localhost","hint":"broker 的 IPv4 地址或 localhost"},)"
           R"({"key":"port","title":"端口","category":"MQTT 连接","type":"int","default":1883,"min":1,"max":65535},)"
           R"({"key":"clientId","title":"客户端 ID","category":"MQTT 连接","type":"text","default":"","hint":"空 = quartz-<计算机名>-<实例编号>；同一 broker 上不能重复"},)"
           R"({"key":"keepAliveSec","title":"保活","category":"MQTT 连接","type":"int","default":30,"min":1,"max":600,"suffix":"s"},)"
           R"({"key":"reconnectSec","title":"重连间隔","category":"MQTT 连接","type":"real","default":2,"min":0.5,"max":60,"step":0.5,"suffix":"s"},)"
           R"({"key":"auth","title":"用户名 / 密码认证","category":"认证","type":"bool","default":false},)"
           R"({"key":"username","title":"用户名","category":"认证","type":"text","default":""},)"
           R"({"key":"password","title":"密码","category":"认证","type":"password","default":"","hint":"明文存在本机配置里；连接不加密（没有 TLS）"},)"
           R"({"key":"topicPrefix","title":"主题前缀","category":"主题与消息","type":"text","default":"quartz","hint":"如 quartz → quartz/state、quartz/action"},)"
           R"({"key":"compactJson","title":"紧凑 JSON","category":"主题与消息","type":"bool","default":true},)"
           R"({"key":"jsonIndent","title":"JSON 缩进","category":"主题与消息","type":"int","default":2,"min":0,"max":8},)"
           R"({"key":"publishErrors","title":"发布错误","category":"主题与消息","type":"bool","default":true},)"
           R"({"key":"publishRecipes","title":"发布配方数据","category":"主题与消息","type":"bool","default":true},)"
           R"({"key":"publishResults","title":"发布结果","category":"主题与消息","type":"bool","default":true},)"
           R"({"key":"offlineResults","title":"断线补发结果","category":"主题与消息","type":"int","default":1000,"min":0,"max":100000,"suffix":"条","hint":"和 broker 断开期间的结果先攒着、连上后按先后补发（只补 result 整条）；0 = 不补"},)"
           R"({"key":"qosStatus","title":"状态的 QoS","category":"QoS","type":"enum","default":1,"items":[{"value":0},{"value":1},{"value":2}]},)"
           R"({"key":"qosErrors","title":"错误的 QoS","category":"QoS","type":"enum","default":2,"items":[{"value":0},{"value":1},{"value":2}]},)"
           R"({"key":"qosRecipes","title":"配方的 QoS","category":"QoS","type":"enum","default":2,"items":[{"value":0},{"value":1},{"value":2}]},)"
           R"({"key":"qosResults","title":"结果的 QoS","category":"QoS","type":"enum","default":0,"items":[{"value":0},{"value":1},{"value":2}]}])";
}

// 20261020 ZJH 点分十进制 IPv4（同 TCP 文本插件；四段 0–255）
inline bool isIpv4(std::string_view s) {
    int nParts = 0;   // 20261020 ZJH 段数
    std::size_t i = 0;
    for (;;) {
        const std::size_t nStart = i;
        int n = 0;   // 20261020 ZJH 这一段的值
        while (i < s.size() && s[i] >= '0' && s[i] <= '9' && i - nStart < 3) n = n * 10 + (s[i++] - '0');
        if (i == nStart || n > 255 || (i < s.size() && s[i] >= '0' && s[i] <= '9')) return false;
        ++nParts;
        if (i == s.size()) return nParts == 4;
        if (s[i] != '.' || nParts == 4) return false;
        ++i;
    }
}

// 20261020 ZJH 主题前缀合不合规（不空、不含通配符 + #、不以 / 开头或结尾、没有空段、不超过 1000 字节）
inline bool prefixValid(std::string_view s, std::string* pWhy) {
    if (s.empty()) { *pWhy = "主题前缀不能空"; return false; }
    if (s.find_first_of("+#") != std::string_view::npos) { *pWhy = "主题前缀不能含通配符 + 或 #"; return false; }
    if (s.front() == '/' || s.back() == '/') { *pWhy = "主题前缀不能以 / 开头或结尾"; return false; }
    if (s.find("//") != std::string_view::npos) { *pWhy = "主题前缀不能有空段（//）"; return false; }
    if (s.size() > 1000) { *pWhy = "主题前缀太长"; return false; }
    return true;
}

// 20261020 ZJH 校验：{messages, fields, disabled}（只看配置本身，不连 broker）
inline std::string validateJson(const kit::InstanceConfig& cfg) {
    const Settings s = settingsOf(cfg);   // 20261020 ZJH 设置
    std::vector<std::pair<std::string, std::string>> vecMsg;      // 20261020 ZJH (级别, 文字)
    std::vector<std::pair<std::string, std::string>> vecFields;   // 20261020 ZJH (键, 级别)
    if (s.strHost != "localhost" && !isIpv4(s.strHost)) {
        vecMsg.emplace_back("error", "broker 地址要写 IPv4 地址或 localhost（不解析主机名）");
        vecFields.emplace_back("hostname", "error");
    }
    std::string strWhy;   // 20261020 ZJH 前缀不合规的原因
    if (!prefixValid(s.strPrefix, &strWhy)) {
        vecMsg.emplace_back("error", strWhy);
        vecFields.emplace_back("topicPrefix", "error");
    }
    if (s.bAuth && s.strUser.empty()) {
        vecMsg.emplace_back("error", "认证开着要填用户名");
        vecFields.emplace_back("username", "error");
    }
    // 20261020 ZJH 3.1.1 只保证 23 字节以内能用（取舍 D-m）：只看用户填的——缺省的带计算机名、校验时又不知道计算机名，不提醒（Q15d 变异 P03：原写法的「填了没有」判断是死的）
    if (cfg.paramStr("clientId").size() > 23) {
        vecMsg.emplace_back("warning", "客户端 ID 超过 23 字节：有的 broker 会拒");
        vecFields.emplace_back("clientId", "warning");
    }
    std::string strMsgs;
    for (const auto& m : vecMsg) strMsgs += (strMsgs.empty() ? "" : ",") + kit::JsonObjectWriter().str("level", m.first).str("text", m.second).text();
    kit::JsonObjectWriter fields;
    for (const auto& f : vecFields) fields.str(f.first, f.second);
    std::string strDisabled;   // 20261020 ZJH 压灰：认证关时用户名 / 密码；紧凑时缩进
    if (!s.bAuth) strDisabled += R"("username","password")";
    if (s.bCompactJson) strDisabled += std::string(strDisabled.empty() ? "" : ",") + R"("jsonIndent")";
    // 20261020 ZJH 发布开关关着：对应的 QoS 不起作用（照 MERLIC：只在开着时适用；评审 B-M3）
    if (!s.bPublishErrors) strDisabled += std::string(strDisabled.empty() ? "" : ",") + R"("qosErrors")";
    if (!s.bPublishRecipes) strDisabled += std::string(strDisabled.empty() ? "" : ",") + R"("qosRecipes")";
    if (!s.bPublishResults) strDisabled += std::string(strDisabled.empty() ? "" : ",") + R"("qosResults","offlineResults")";   // 20261021 ZJH HC13-P5：补发条数同样只在发结果时适用
    return kit::JsonObjectWriter().raw("messages", "[" + strMsgs + "]").raw("fields", fields.text()).raw("disabled", "[" + strDisabled + "]").text();
}

// ===========================================================================
// 20261020 ZJH 主题
// ===========================================================================
inline std::string topicOf(const Settings& s, std::string_view sub) { return s.strPrefix + "/" + std::string(sub); }

// ===========================================================================
// 20261020 ZJH 动作（收 {prefix}/action）
// ===========================================================================
// 20261020 ZJH 一条动作的解析结论
struct ActionParse {
    bool        bOk = false;       // 20261020 ZJH 能交给宿主
    std::string strHostJson;       // 20261020 ZJH 宿主的动作 JSON
    std::string strActionType;     // 20261020 ZJH 原文的 actionType（错误的 cause 用；认不出 = 空）
    std::string strError;          // 20261020 ZJH 不能执行的原因
};

// 20261020 ZJH MERLIC 的动作 JSON → 宿主动作 JSON（设计 R4）；userId 原样带回 ActionDone
inline ActionParse parseAction(std::string_view payload, const std::string& strUserId) {
    ActionParse result;   // 20261020 ZJH 结论
    // 20261020 ZJH 原文不是 UTF-8：不解析（原文会拼进错误载荷；评审 A-M7）
    if (!kit::isValidUtf8(payload)) {
        result.strError = "动作不是 UTF-8 文字";
        return result;
    }
    kit::JsonValue objAction;
    std::string strErr;
    if (!kit::parseJson(payload, &objAction, &strErr) || !objAction.isObject()) {
        result.strError = "动作不是 JSON 对象：" + strErr;
        return result;
    }
    result.strActionType = objAction["actionType"].toStr();
    // 20261020 ZJH 动作名对照（SelectMode 看 mode）
    static const char* const s_plain[] = {"PrepareRecipe", "UnprepareRecipe", "StartSingleJob", "StartContinuous", "Halt", "Reset", "Stop", "Abort"};
    std::string strHostAction;   // 20261020 ZJH 宿主的动作名
    for (const char* sz : s_plain) {
        if (result.strActionType == sz) strHostAction = sz;
    }
    if (result.strActionType == "SelectMode") {
        if (objAction["mode"].toStr() == "Automatic") strHostAction = "SelectModeAutomatic";
        else {
            result.strError = "SelectMode 只支持 mode = Automatic（接管请在 Quartz 界面上做）";
            return result;
        }
    }
    if (strHostAction.empty()) {
        result.strError = result.strActionType.empty() ? std::string("缺 actionType") : "认不出的 actionType：" + result.strActionType;
        result.strActionType.clear();   // 20261020 ZJH cause 只能是认得的动作名（照 MERLIC 的 error.json）
        return result;
    }
    // 20261020 ZJH 作业参数覆盖还不支持：非空就不执行（取舍 D-e）；不是数组也不是 null 的说清楚（评审 A-M7：原来静默忽略）
    const kit::JsonValue& arrParams = objAction["parameters"];
    if (!arrParams.isNull() && !arrParams.isArray()) {
        result.strError = "parameters 要是数组或 null";
        return result;
    }
    if (arrParams.isArray() && arrParams.size() > 0) {
        result.strError = "作业参数覆盖（parameters）还不支持：动作没有执行";
        return result;
    }
    kit::JsonObjectWriter writerHost;   // 20261020 ZJH 宿主动作
    writerHost.str("action", strHostAction);
    // 20261020 ZJH recipeId：MERLIC 写成串（"3"），也收数；准备配方要它，起作业时带了也交给宿主——宿主在执行那一刻核是不是准备着的那个（评审 A-I4 / B-I1）
    const kit::JsonValue& valRecipe = objAction["recipeId"];
    long long nRecipe = -1;   // 20261020 ZJH 配方号（-1 = 没给）
    if (valRecipe.isString()) {
        const std::string& strRid = valRecipe.toStr();
        bool bDigits = !strRid.empty() && strRid.size() <= 10;
        for (const char c : strRid) bDigits = bDigits && c >= '0' && c <= '9';
        if (!bDigits) {
            result.strError = "recipeId 不是配方号：" + strRid;
            return result;
        }
        nRecipe = std::stoll(strRid);
    } else if (valRecipe.isNumber()) {
        nRecipe = valRecipe.toInt(-2);
        if (nRecipe < 0) {
            result.strError = "recipeId 不是配方号";
            return result;
        }
    }
    if (strHostAction == "PrepareRecipe") {
        if (nRecipe < 0) {
            result.strError = "PrepareRecipe 要 recipeId";
            return result;
        }
        writerHost.num("recipeId", nRecipe);
    }
    if (strHostAction == "StartSingleJob" || strHostAction == "StartContinuous") {
        if (nRecipe >= 0) writerHost.num("recipeId", nRecipe);   // 20261020 ZJH 宿主核对
        // 20261020 ZJH measId / partId：串或 null（照 MERLIC 的 action.json）；别的类型说清楚（评审 A-M7）
        for (const char* szKey : {"measId", "partId"}) {
            const kit::JsonValue& valId = objAction[szKey];
            if (valId.isString()) writerHost.str(szKey, valId.toStr());
            else if (!valId.isNull()) {
                result.strError = std::string(szKey) + " 要是字符串或 null";
                return result;
            }
        }
    }
    writerHost.str("userId", strUserId);
    result.strHostJson = writerHost.text();
    result.bOk = true;
    return result;
}

// ===========================================================================
// 20261020 ZJH 状态（retained）
// ===========================================================================
// 20261020 ZJH 由宿主的状态快照算出的几个状态主题的载荷（JSON 文字）
struct StatusTopics {
    std::string strState;            // 20261020 ZJH {prefix}/state：如 "Ready"；接管时 "FrontendAccess"（取舍 D-d）
    std::string strMode;             // 20261020 ZJH {prefix}/mode："Automatic" / "FrontendAccess"
    std::string strRunningJobId;     // 20261020 ZJH {prefix}/status/runningJobId：作业号或 null
    std::string strPreparedIds;      // 20261020 ZJH {prefix}/preparedRecipeIds：["3"] / []
};

inline StatusTopics statusTopics(const kit::JsonValue& st) {
    StatusTopics t;   // 20261020 ZJH 结果
    const bool bTaken = st["takenOver"].toBool();   // 20261020 ZJH 界面接管着
    const std::string strState = st["state"].toStr();
    t.strState = kit::jsonQuote(bTaken ? std::string("FrontendAccess") : strState);
    // 20261020 ZJH 还在启动（Preoperational）：模式还没有，发 null（MERLIC 的 mode 枚举含 null；评审 A-M10）
    t.strMode = strState == "Preoperational" && !bTaken ? std::string("null") : kit::jsonQuote(bTaken ? "FrontendAccess" : "Automatic");
    const bool bRunning = strState == "SingleExecution" || strState == "ContinuousExecution";   // 20261020 ZJH 有作业在跑
    const long long nJob = st["jobId"].toInt(0);
    t.strRunningJobId = (bRunning && nJob > 0) ? std::to_string(nJob) : "null";
    const long long nRecipe = st["recipeNo"].toInt(0);   // 20261020 ZJH 准备着的配方号（0 = 没有）
    t.strPreparedIds = nRecipe > 0 ? "[" + kit::jsonQuote(std::to_string(nRecipe)) + "]" : "[]";
    return t;
}

// 20261020 ZJH {prefix}/recipes：[{"id": "3", "description": "名字", "inputs": [], "outputs": [], "outputData": []}]（取舍 D-f）；另给每个配方的 isPrepared
inline std::string recipesPayload(const kit::JsonValue& arr, std::vector<std::pair<std::string, bool>>* pPrepared) {
    std::string strOut = "[";   // 20261020 ZJH 结果
    pPrepared->clear();
    for (std::size_t i = 0; i < arr.size(); ++i) {
        const kit::JsonValue& r = arr.at(i);
        const std::string strId = std::to_string(r["recipeNo"].toInt(0));
        if (i) strOut += ",";
        strOut += kit::JsonObjectWriter().str("id", strId).str("description", r["name"].toStr()).raw("inputs", "[]").raw("outputs", "[]").raw("outputData", "[]").text();
        pPrepared->emplace_back(strId, r["prepared"].toBool());
    }
    return strOut + "]";
}

// ===========================================================================
// 20261020 ZJH 结果（不 retained）
// ===========================================================================
// 20261020 ZJH 一个 JSON 值原样写回（数照原文、串转义、数组逐个）——结果的值要保持原样
inline std::string rawJson(const kit::JsonValue& v) {
    switch (v.type()) {
        case kit::JsonValue::Type::String: return kit::jsonQuote(v.toStr());
        case kit::JsonValue::Type::Number: return v.numberText();
        case kit::JsonValue::Type::Bool: return v.toBool() ? "true" : "false";
        case kit::JsonValue::Type::Array: {
            std::string s = "[";
            for (std::size_t i = 0; i < v.size(); ++i) s += (i ? "," : "") + rawJson(v.at(i));
            return s + "]";
        }
        default: return "null";   // 20261020 ZJH null / 对象（结果值不会是对象）
    }
}

// 20261020 ZJH Q15f-P1（设计 2026-10-20-quartz-q15f-save-results-design R6）：宿主结果记录的 timing → MERLIC 的 processingTimes；没有计时 = null
inline std::string processingTimesJson(const kit::JsonValue& t) {
    if (!t.isObject()) return "null";   // 20261020 ZJH 没有计时（超时补的、旧宿主）：同原来写 null
    return kit::JsonObjectWriter()
        .raw("executionStartTime", rawJson(t["execStart"]))          // 20261020 ZJH 执行开始（RFC 3339 串）
        .raw("executionEndTime", rawJson(t["execEnd"]))              // 20261020 ZJH 执行结束
        .raw("acquisitionDurationMillis", rawJson(t["acqMs"]))       // 20261020 ZJH 采集耗时（毫秒，数照原文）
        .raw("processingDurationMillis", rawJson(t["procMs"]))       // 20261020 ZJH 处理耗时
        .text();   // 20261020 ZJH 交回紧凑 JSON
}

// 20261020 ZJH 一条结果的主题与载荷：{prefix}/recipes/{配方号}/result 与每个值的 /result/content/{序号}/value
struct ResultTopics {
    std::string strRecipeId;                                    // 20261020 ZJH 配方号（主题里用）
    std::string strResult;                                      // 20261020 ZJH result 的载荷（紧凑 JSON）
    std::vector<std::pair<std::string, std::string>> vecValues; // 20261020 ZJH (content/{序号}/value 的相对主题, 载荷)
};

inline ResultTopics resultTopics(const kit::JsonValue& rec) {
    ResultTopics t;   // 20261020 ZJH 结果
    t.strRecipeId = std::to_string(rec["recipeNo"].toInt(0));
    std::string strContent = "[";   // 20261020 ZJH content 数组
    const kit::JsonValue& arr = rec["values"];
    for (std::size_t i = 0; i < arr.size(); ++i) {
        const kit::JsonValue& e = arr.at(i);
        // 20261020 ZJH 值：无效 null、多值数组、单值原样
        const std::string strValue = !e["valid"].toBool() ? std::string("null") : (e.has("values") ? rawJson(e["values"]) : rawJson(e["value"]));
        if (i) strContent += ",";
        strContent += kit::JsonObjectWriter().str("name", e["name"].toStr()).raw("value", strValue).text();
        t.vecValues.emplace_back("result/content/" + std::to_string(i) + "/value", strValue);
    }
    strContent += "]";
    const auto strOrNull = [&rec](const char* key) {   // 20261020 ZJH 空串写 null（照 MERLIC：没给就是 null）
        const std::string& s = rec[key].toStr();
        return s.empty() ? std::string("null") : kit::jsonQuote(s);
    };
    t.strResult = kit::JsonObjectWriter()
                      .num("id", rec["resultId"].toInt(0))
                      .str("recipeId", t.strRecipeId)
                      .num("jobId", rec["jobId"].toInt(0))
                      .raw("measId", strOrNull("measId"))
                      .raw("partId", strOrNull("partId"))
                      .raw("timestamp", rawJson(rec["timestamp"]))
                      .raw("processingTimes", processingTimesJson(rec["timing"]))   // 20261020 ZJH Q15f-P1：每件计时（没有 = null）
                      .str("resultState", rec["state"].toStr())
                      .raw("content", strContent)
                      .text();
    return t;
}

// ===========================================================================
// 20261020 ZJH 错误（不 retained）
// ===========================================================================
// 20261020 ZJH 原因的第一句：到第一个「：」/「。」/ 换行为止，最多 80 字符（按 UTF-8 字符数；取舍 D-l）
inline std::string briefOf(const std::string& strWhy) {
    std::string strOut;   // 20261020 ZJH 结果
    std::size_t i = 0;
    int nChars = 0;    // 20261020 ZJH 已取的字符数
    while (i < strWhy.size() && nChars < 80) {
        const unsigned char c = static_cast<unsigned char>(strWhy[i]);
        const std::size_t nLen = c < 0x80 ? 1 : ((c & 0xE0) == 0xC0 ? 2 : ((c & 0xF0) == 0xE0 ? 3 : 4));   // 20261020 ZJH 这个字符几个字节
        const std::string strCh = strWhy.substr(i, nLen);
        if (strCh == "\xEF\xBC\x9A" || strCh == "\xE3\x80\x82" || strCh == "\n" || strCh == "\r") break;   // 20261020 ZJH 「：」「。」换行
        strOut += strCh;
        i += nLen;
        ++nChars;
    }
    return strOut;
}

// 20261020 ZJH Q15d 评审 A-M6（取舍 D-w）：插件自己产生的错误码，占 0x2Dxx（产线的码在 0x21xx–0x28xx，不撞）。
// 原来插件拒的发 0、宿主当场拒的发 1–5：0 在很多对端眼里是「没有错」，3 也和别的码空间分不开
constexpr long long kErrActionRejected = 0x2D01;   // 20261020 ZJH 插件没执行：读不出 / 认不出 / 不支持 / 字段类型不对（cause = 认得的动作名，否则 null）
constexpr long long kErrHostRefusedBase = 0x2D10;  // 20261020 ZJH 宿主当场拒：0x2D10 + queueAction 的返回码（0x2D11 只有监视、0x2D12 实例在停、0x2D13 字段不对、0x2D14 宿主已退出、0x2D15 在途太多）
constexpr long long kErrNoAnswer = 0x2D20;         // 20261020 ZJH 动作 30 s 等不到结论（宿主事件队列满丢了 ActionDone）

// 20261020 ZJH {prefix}/error 的载荷：{"code", "severity": "Error", "cause", "brief", "message"}；cause 空 = null
inline std::string errorPayload(long long nCode, const std::string& strCause, const std::string& strWhy) {
    return kit::JsonObjectWriter()
        .num("code", nCode < 0 ? 0 : (nCode > 65535 ? 65535 : nCode))
        .str("severity", "Error")
        .raw("cause", strCause.empty() ? std::string("null") : kit::jsonQuote(strCause))
        .str("brief", briefOf(strWhy))
        .str("message", strWhy)
        .text();
}

// 20261020 ZJH 按设置写出 JSON：紧凑原样，不紧凑重排缩进（MERLIC 的 Compact JSON / JSON indentation level）
inline std::string formatJson(const std::string& strCompact, const Settings& s) {
    if (s.bCompactJson) return strCompact;
    kit::JsonValue v;
    if (!kit::parseJson(strCompact, &v)) return strCompact;
    return kit::jsonDump(v, s.nJsonIndent);
}

}   // namespace quartz::mqttplugin
