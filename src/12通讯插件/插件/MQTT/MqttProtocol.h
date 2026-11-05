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

namespace kit = quartz::commkit;  // 20261031 ZJH 插件工具头的短别名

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
        if (nCap == 0) return false;  // 20261031 ZJH 上限为 0：不攒，交调用方丢掉
        const std::size_t nLen = strTopic.size() + strPayload.size();   // 20261021 ZJH 这一条的字节
        // 20261031 ZJH 条数到顶或加上这条超字节上限：从最旧的起丢，扣字节并计数
        while (!deq.empty() && (deq.size() >= nCap || nBytes + nLen > kMaxBytes)) { nBytes -= deq.front().first.size() + deq.front().second.size(); deq.pop_front(); ++nDropped; }
        deq.emplace_back(strTopic, strPayload);  // 20261031 ZJH 最新的排到最后
        nBytes += nLen;  // 20261031 ZJH 累加字节数
        return true;     // 20261031 ZJH 已收下
    }
    // 20261021 ZJH 插一条到最前（比缓冲里的都早：断线那一刻还在途 / 排队的）。满了的话它就是最旧的那一条：不收、计数
    bool pushFront(const std::string& strTopic, const std::string& strPayload) {
        if (nCap == 0) return false;  // 20261031 ZJH 上限为 0：不攒
        const std::size_t nLen = strTopic.size() + strPayload.size();                       // 20261031 ZJH 这一条的字节（主题 + 载荷）
        if (deq.size() >= nCap || nBytes + nLen > kMaxBytes) { ++nDropped; return true; }   // 20261021 ZJH 收下了（按「满了丢最旧」丢的正是它）
        deq.emplace_front(strTopic, strPayload);  // 20261031 ZJH 放到最前，补发时最先出
        nBytes += nLen;  // 20261031 ZJH 累加字节数
        return true;     // 20261031 ZJH 已收下
    }
    // 20261021 ZJH 取最前一条（补发）
    std::pair<std::string, std::string> popFront() {
        std::pair<std::string, std::string> pr = std::move(deq.front());  // 20261031 ZJH 移出最前一条（调用方保证不空）
        deq.pop_front();  // 20261031 ZJH 从队列删掉
        nBytes -= pr.first.size() + pr.second.size();                     // 20261031 ZJH 扣掉它的字节
        return pr;        // 20261031 ZJH 交给调用方补发
    }
    void clear() { deq.clear(); nBytes = 0; nDropped = 0; }               // 20261031 ZJH 清空缓冲，字节与丢弃计数归零
};

// 20261021 ZJH HC13-P5：这是不是一条结果整条的主题（…/recipes/<号>/result）——断线时在途 / 排队的消息里只有它们进补发缓冲
inline bool isResultTopic(std::string_view strTopic) {
    constexpr std::string_view kTail = "/result";  // 20261031 ZJH 结果整条主题的结尾段
    return strTopic.size() > kTail.size() && strTopic.substr(strTopic.size() - kTail.size()) == kTail;  // 20261031 ZJH 比结尾段长且以它结尾才算
}

// 20261020 ZJH QoS 参数（枚举值是数 0 / 1 / 2）钳到 0–2
inline int qosOf(const kit::InstanceConfig& cfg, std::string_view key, int nDef) {
    const long long n = cfg.paramInt(key, nDef);  // 20261031 ZJH 读参数，缺省用 nDef
    return n < 0 ? 0 : (n > 2 ? 2 : static_cast<int>(n));  // 20261031 ZJH 小于 0 取 0，大于 2 取 2
}

// 20261020 ZJH strMachine = 本机计算机名（插件取，用例给）：缺省客户端 ID 带上它，两台 Quartz 共用一个 broker 不撞（评审 A-I3）
inline Settings settingsOf(const kit::InstanceConfig& cfg, const std::string& strMachine = std::string()) {
    Settings s;   // 20261020 ZJH 结果
    s.strHost = cfg.paramStr("hostname", "localhost");  // 20261031 ZJH broker 地址
    s.nPort = static_cast<int>(cfg.paramInt("port", 1883));  // 20261031 ZJH broker 端口
    s.strClientId = cfg.paramStr("clientId");                // 20261031 ZJH 用户填的客户端 ID（可空）
    if (s.strClientId.empty()) s.strClientId = "quartz-" + (strMachine.empty() ? std::string() : strMachine + "-") + std::to_string(cfg.nId);   // 20261020 ZJH 缺省（取舍 D-q）
    s.nKeepAliveSec = static_cast<int>(cfg.paramInt("keepAliveSec", 30));  // 20261031 ZJH 保活秒数
    s.dReconnectSec = cfg.paramReal("reconnectSec", 2.0);                  // 20261031 ZJH 重连间隔秒数
    s.bAuth = cfg.paramBool("auth");  // 20261031 ZJH 是否用户名 / 密码认证
    s.strUser = cfg.paramStr("username");  // 20261031 ZJH 用户名
    s.strPassword = cfg.paramStr("password");  // 20261031 ZJH 密码
    s.strPrefix = cfg.paramStr("topicPrefix", "quartz");  // 20261031 ZJH 主题前缀
    s.bCompactJson = cfg.paramBool("compactJson", true);  // 20261031 ZJH 是否紧凑 JSON
    s.nJsonIndent = static_cast<int>(cfg.paramInt("jsonIndent", 2));  // 20261031 ZJH 不紧凑时的缩进
    s.bPublishErrors = cfg.paramBool("publishErrors", true);          // 20261031 ZJH 是否发错误
    s.bPublishRecipes = cfg.paramBool("publishRecipes", true);        // 20261031 ZJH 是否发配方
    s.bPublishResults = cfg.paramBool("publishResults", true);        // 20261031 ZJH 是否发结果
    s.nQosStatus = qosOf(cfg, "qosStatus", 1);                        // 20261031 ZJH 状态的 QoS，钳到 0 到 2
    s.nQosErrors = qosOf(cfg, "qosErrors", 2);                        // 20261031 ZJH 错误的 QoS
    s.nQosRecipes = qosOf(cfg, "qosRecipes", 2);                      // 20261031 ZJH 配方的 QoS
    s.nQosResults = qosOf(cfg, "qosResults", 0);                       // 20261031 ZJH 结果的 QoS
    const long long nOffline = cfg.paramInt("offlineResults", 1000);   // 20261021 ZJH HC13-P5：断线补发条数
    s.nOfflineResults = nOffline < 0 ? 0 : (nOffline > 100000 ? 100000 : static_cast<int>(nOffline));   // 20261021 ZJH 钳到 [0, 100000]
    return s;  // 20261031 ZJH 交回整理好的设置
}

// 20261020 ZJH 参数声明（类别照 MERLIC：连接 / 认证 / 主题与消息 / QoS）
inline const char* paramSpecsJson() {
    // 20261031 ZJH 返回参数声明 JSON 数组（宿主据此收拾配置、生成配置页），多段原始串相接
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
    std::size_t i = 0;  // 20261031 ZJH 读位置
    for (;;) {          // 20261031 ZJH 逐段读，每段后面要么是点要么到末尾
        const std::size_t nStart = i;  // 20261031 ZJH 这一段的开头
        int n = 0;   // 20261020 ZJH 这一段的值
        // 20261031 ZJH 读最多 3 位数字累成段值
        while (i < s.size() && s[i] >= '0' && s[i] <= '9' && i - nStart < 3) n = n * 10 + (s[i++] - '0');
        if (i == nStart || n > 255 || (i < s.size() && s[i] >= '0' && s[i] <= '9')) return false;  // 20261031 ZJH 空段、超 255 或第 4 位还是数字：不合规
        ++nParts;    // 20261031 ZJH 段数加一
        if (i == s.size()) return nParts == 4;  // 20261031 ZJH 读到末尾：正好 4 段才合规
        if (s[i] != '.' || nParts == 4) return false;  // 20261031 ZJH 段后不是点，或已有 4 段还没完：不合规
        ++i;         // 20261031 ZJH 跳过点
    }
}

// 20261020 ZJH 主题前缀合不合规（不空、不含通配符 + #、不以 / 开头或结尾、没有空段、不超过 1000 字节）
inline bool prefixValid(std::string_view s, std::string* pWhy) {
    if (s.empty()) { *pWhy = "主题前缀不能空"; return false; }  // 20261031 ZJH 空前缀
    if (s.find_first_of("+#") != std::string_view::npos) { *pWhy = "主题前缀不能含通配符 + 或 #"; return false; }  // 20261031 ZJH 含 MQTT 通配符
    if (s.front() == '/' || s.back() == '/') { *pWhy = "主题前缀不能以 / 开头或结尾"; return false; }               // 20261031 ZJH 首尾带斜杠
    if (s.find("//") != std::string_view::npos) { *pWhy = "主题前缀不能有空段（//）"; return false; }              // 20261031 ZJH 有空段
    if (s.size() > 1000) { *pWhy = "主题前缀太长"; return false; }  // 20261031 ZJH 超长
    return true;  // 20261031 ZJH 合规
}

// 20261020 ZJH 校验：{messages, fields, disabled}（只看配置本身，不连 broker）
inline std::string validateJson(const kit::InstanceConfig& cfg) {
    const Settings s = settingsOf(cfg);   // 20261020 ZJH 设置
    std::vector<std::pair<std::string, std::string>> vecMsg;      // 20261020 ZJH (级别, 文字)
    std::vector<std::pair<std::string, std::string>> vecFields;   // 20261020 ZJH (键, 级别)
    if (s.strHost != "localhost" && !isIpv4(s.strHost)) {         // 20261031 ZJH 不是 localhost 也不是 IPv4
        vecMsg.emplace_back("error", "broker 地址要写 IPv4 地址或 localhost（不解析主机名）");  // 20261031 ZJH 报错：不解析主机名
        vecFields.emplace_back("hostname", "error");              // 20261031 ZJH 标红地址字段
    }
    std::string strWhy;   // 20261020 ZJH 前缀不合规的原因
    if (!prefixValid(s.strPrefix, &strWhy)) {                     // 20261031 ZJH 前缀不合规
        vecMsg.emplace_back("error", strWhy);                     // 20261031 ZJH 报错，带具体原因
        vecFields.emplace_back("topicPrefix", "error");           // 20261031 ZJH 标红前缀字段
    }
    if (s.bAuth && s.strUser.empty()) {  // 20261031 ZJH 开了认证却没填用户名
        vecMsg.emplace_back("error", "认证开着要填用户名");                // 20261031 ZJH 报错：认证开着必须填用户名
        vecFields.emplace_back("username", "error");              // 20261031 ZJH 标红用户名字段
    }
    // 20261020 ZJH 3.1.1 只保证 23 字节以内能用（取舍 D-m）：只看用户填的——缺省的带计算机名、校验时又不知道计算机名，不提醒（Q15d 变异 P03：原写法的「填了没有」判断是死的）
    if (cfg.paramStr("clientId").size() > 23) {
        vecMsg.emplace_back("warning", "客户端 ID 超过 23 字节：有的 broker 会拒");  // 20261031 ZJH 只提醒，不拦启动
        vecFields.emplace_back("clientId", "warning");                   // 20261031 ZJH 客户端 ID 字段标黄
    }
    std::string strMsgs;  // 20261031 ZJH 消息数组的元素文字
    // 20261031 ZJH 每条消息拼成一个 level 加 text 的对象，逗号相连
    for (const auto& m : vecMsg) strMsgs += (strMsgs.empty() ? "" : ",") + kit::JsonObjectWriter().str("level", m.first).str("text", m.second).text();
    kit::JsonObjectWriter fields;  // 20261031 ZJH 字段级别对象
    for (const auto& f : vecFields) fields.str(f.first, f.second);  // 20261031 ZJH 每个字段写成 键: 级别
    std::string strDisabled;   // 20261020 ZJH 压灰：认证关时用户名 / 密码；紧凑时缩进
    if (!s.bAuth) strDisabled += R"("username","password")";        // 20261031 ZJH 不认证：用户名与密码压灰
    if (s.bCompactJson) strDisabled += std::string(strDisabled.empty() ? "" : ",") + R"("jsonIndent")";  // 20261031 ZJH 紧凑 JSON：缩进压灰
    // 20261020 ZJH 发布开关关着：对应的 QoS 不起作用（照 MERLIC：只在开着时适用；评审 B-M3）
    if (!s.bPublishErrors) strDisabled += std::string(strDisabled.empty() ? "" : ",") + R"("qosErrors")";
    if (!s.bPublishRecipes) strDisabled += std::string(strDisabled.empty() ? "" : ",") + R"("qosRecipes")";                    // 20261031 ZJH 不发配方：配方 QoS 压灰
    if (!s.bPublishResults) strDisabled += std::string(strDisabled.empty() ? "" : ",") + R"("qosResults","offlineResults")";   // 20261021 ZJH HC13-P5：补发条数同样只在发结果时适用
    // 20261031 ZJH 拼出 messages、fields、disabled 三项返回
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
        result.strError = "动作不是 UTF-8 文字";  // 20261031 ZJH 原文不是 UTF-8：记原因
        return result;                      // 20261031 ZJH 不能执行
    }
    kit::JsonValue objAction;               // 20261031 ZJH 解析出的动作对象
    std::string strErr;                     // 20261031 ZJH 解析失败的原因
    if (!kit::parseJson(payload, &objAction, &strErr) || !objAction.isObject()) {  // 20261031 ZJH 解析失败或顶层不是对象
        result.strError = "动作不是 JSON 对象：" + strErr;  // 20261031 ZJH 记原因
        return result;                      // 20261031 ZJH 不能执行
    }
    result.strActionType = objAction["actionType"].toStr();  // 20261031 ZJH 记下原文的动作名
    // 20261020 ZJH 动作名对照（SelectMode 看 mode）
    static const char* const s_plain[] = {"PrepareRecipe", "UnprepareRecipe", "StartSingleJob", "StartContinuous", "Halt", "Reset", "Stop", "Abort"};
    std::string strHostAction;   // 20261020 ZJH 宿主的动作名
    for (const char* sz : s_plain) {  // 20261031 ZJH 在不需额外字段的动作名里找
        if (result.strActionType == sz) strHostAction = sz;  // 20261031 ZJH 同名即为宿主动作名
    }
    if (result.strActionType == "SelectMode") {              // 20261031 ZJH SelectMode 要看 mode 字段
        if (objAction["mode"].toStr() == "Automatic") strHostAction = "SelectModeAutomatic";  // 20261031 ZJH 只认 Automatic
        else {  // 20261031 ZJH 别的模式：不支持
            result.strError = "SelectMode 只支持 mode = Automatic（接管请在 Quartz 界面上做）";            // 20261031 ZJH 记原因：接管只能在界面做
            return result;  // 20261031 ZJH 不能执行
        }
    }
    if (strHostAction.empty()) {        // 20261031 ZJH 认不出动作名
        // 20261031 ZJH 缺 actionType 与认不出分两种说法
        result.strError = result.strActionType.empty() ? std::string("缺 actionType") : "认不出的 actionType：" + result.strActionType;
        result.strActionType.clear();   // 20261020 ZJH cause 只能是认得的动作名（照 MERLIC 的 error.json）
        return result;                  // 20261031 ZJH 不能执行
    }
    // 20261020 ZJH 作业参数覆盖还不支持：非空就不执行（取舍 D-e）；不是数组也不是 null 的说清楚（评审 A-M7：原来静默忽略）
    const kit::JsonValue& arrParams = objAction["parameters"];
    if (!arrParams.isNull() && !arrParams.isArray()) {  // 20261031 ZJH 既不是 null 也不是数组
        result.strError = "parameters 要是数组或 null";      // 20261031 ZJH 记原因
        return result;  // 20261031 ZJH 不能执行
    }
    if (arrParams.isArray() && arrParams.size() > 0) {  // 20261031 ZJH 非空数组：作业参数覆盖还不支持
        result.strError = "作业参数覆盖（parameters）还不支持：动作没有执行";  // 20261031 ZJH 记原因
        return result;                  // 20261031 ZJH 不能执行
    }
    kit::JsonObjectWriter writerHost;   // 20261020 ZJH 宿主动作
    writerHost.str("action", strHostAction);  // 20261031 ZJH 写动作名
    // 20261020 ZJH recipeId：MERLIC 写成串（"3"），也收数；准备配方要它，起作业时带了也交给宿主——宿主在执行那一刻核是不是准备着的那个（评审 A-I4 / B-I1）
    const kit::JsonValue& valRecipe = objAction["recipeId"];
    long long nRecipe = -1;   // 20261020 ZJH 配方号（-1 = 没给）
    if (valRecipe.isString()) {  // 20261031 ZJH 字符串形式的配方号
        const std::string& strRid = valRecipe.toStr();  // 20261031 ZJH 配方号原文
        bool bDigits = !strRid.empty() && strRid.size() <= 10;  // 20261031 ZJH 非空且不超过 10 位才可能是配方号
        for (const char c : strRid) bDigits = bDigits && c >= '0' && c <= '9';  // 20261031 ZJH 每个字符都得是数字
        if (!bDigits) {  // 20261031 ZJH 不是纯数字
            result.strError = "recipeId 不是配方号：" + strRid;                       // 20261031 ZJH 记原因
            return result;  // 20261031 ZJH 不能执行
        }
        nRecipe = std::stoll(strRid);  // 20261031 ZJH 转成整数（10 位以内不会溢出）
    } else if (valRecipe.isNumber()) {  // 20261031 ZJH 数字形式的配方号
        nRecipe = valRecipe.toInt(-2);  // 20261031 ZJH 不是整数或超范围取 -2，负整数原样返回
        if (nRecipe < 0) {              // 20261031 ZJH 负数或不是整数
            result.strError = "recipeId 不是配方号";  // 20261031 ZJH 记原因
            return result;                       // 20261031 ZJH 不能执行
        }
    }
    if (strHostAction == "PrepareRecipe") {      // 20261031 ZJH 准备配方必须带配方号
        if (nRecipe < 0) {                       // 20261031 ZJH 没给配方号
            result.strError = "PrepareRecipe 要 recipeId";  // 20261031 ZJH 记原因
            return result;                       // 20261031 ZJH 不能执行
        }
        writerHost.num("recipeId", nRecipe);     // 20261031 ZJH 带上配方号交宿主
    }
    if (strHostAction == "StartSingleJob" || strHostAction == "StartContinuous") {  // 20261031 ZJH 起作业：可带配方号与 measId、partId
        if (nRecipe >= 0) writerHost.num("recipeId", nRecipe);   // 20261020 ZJH 宿主核对
        // 20261020 ZJH measId / partId：串或 null（照 MERLIC 的 action.json）；别的类型说清楚（评审 A-M7）
        for (const char* szKey : {"measId", "partId"}) {
            const kit::JsonValue& valId = objAction[szKey];      // 20261031 ZJH 取这个字段
            if (valId.isString()) writerHost.str(szKey, valId.toStr());  // 20261031 ZJH 字符串：原样交宿主
            else if (!valId.isNull()) {  // 20261031 ZJH 既不是串也不是 null
                result.strError = std::string(szKey) + " 要是字符串或 null";   // 20261031 ZJH 记原因
                return result;           // 20261031 ZJH 不能执行
            }
        }
    }
    writerHost.str("userId", strUserId);  // 20261031 ZJH userId 原样交宿主，ActionDone 带回
    result.strHostJson = writerHost.text();  // 20261031 ZJH 宿主动作 JSON
    result.bOk = true;                       // 20261031 ZJH 可以交给宿主
    return result;                        // 20261031 ZJH 交回解析结论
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

// 20261031 ZJH 由宿主状态快照算出几个状态主题的载荷
inline StatusTopics statusTopics(const kit::JsonValue& st) {
    StatusTopics t;   // 20261020 ZJH 结果
    const bool bTaken = st["takenOver"].toBool();   // 20261020 ZJH 界面接管着
    const std::string strState = st["state"].toStr();  // 20261031 ZJH 宿主的状态名
    t.strState = kit::jsonQuote(bTaken ? std::string("FrontendAccess") : strState);             // 20261031 ZJH 接管时发 FrontendAccess，否则发状态名
    // 20261020 ZJH 还在启动（Preoperational）：模式还没有，发 null（MERLIC 的 mode 枚举含 null；评审 A-M10）
    t.strMode = strState == "Preoperational" && !bTaken ? std::string("null") : kit::jsonQuote(bTaken ? "FrontendAccess" : "Automatic");
    const bool bRunning = strState == "SingleExecution" || strState == "ContinuousExecution";   // 20261020 ZJH 有作业在跑
    const long long nJob = st["jobId"].toInt(0);         // 20261031 ZJH 当前作业号（0 = 没有）
    t.strRunningJobId = (bRunning && nJob > 0) ? std::to_string(nJob) : "null";                 // 20261031 ZJH 在跑且有作业号才发号，否则 null
    const long long nRecipe = st["recipeNo"].toInt(0);   // 20261020 ZJH 准备着的配方号（0 = 没有）
    t.strPreparedIds = nRecipe > 0 ? "[" + kit::jsonQuote(std::to_string(nRecipe)) + "]" : "[]";  // 20261031 ZJH 有准备着的配方发单元素数组，否则空数组
    return t;  // 20261031 ZJH 交回四个状态载荷
}

// 20261020 ZJH {prefix}/recipes：[{"id": "3", "description": "名字", "inputs": [], "outputs": [], "outputData": []}]（取舍 D-f）；另给每个配方的 isPrepared
inline std::string recipesPayload(const kit::JsonValue& arr, std::vector<std::pair<std::string, bool>>* pPrepared) {
    std::string strOut = "[";   // 20261020 ZJH 结果
    pPrepared->clear();         // 20261031 ZJH 先清空准备标记表
    for (std::size_t i = 0; i < arr.size(); ++i) {  // 20261031 ZJH 逐个配方
        const kit::JsonValue& r = arr.at(i);        // 20261031 ZJH 第 i 个配方
        const std::string strId = std::to_string(r["recipeNo"].toInt(0));  // 20261031 ZJH 配方号转成串（MERLIC 的 id 是串）
        if (i) strOut += ",";                       // 20261031 ZJH 第二个起前置逗号
        // 20261031 ZJH 拼一个配方对象，输入、输出、输出数据都给空数组
        strOut += kit::JsonObjectWriter().str("id", strId).str("description", r["name"].toStr()).raw("inputs", "[]").raw("outputs", "[]").raw("outputData", "[]").text();
        pPrepared->emplace_back(strId, r["prepared"].toBool());            // 20261031 ZJH 记下配方号与是否准备着
    }
    return strOut + "]";  // 20261031 ZJH 收尾成数组
}

// ===========================================================================
// 20261020 ZJH 结果（不 retained）
// ===========================================================================
// 20261020 ZJH 一个 JSON 值原样写回（数照原文、串转义、数组逐个）——结果的值要保持原样
inline std::string rawJson(const kit::JsonValue& v) {
    switch (v.type()) {  // 20261031 ZJH 按类型原样写回
        case kit::JsonValue::Type::String: return kit::jsonQuote(v.toStr());  // 20261031 ZJH 字符串加引号转义
        case kit::JsonValue::Type::Number: return v.numberText();             // 20261031 ZJH 数照原文
        case kit::JsonValue::Type::Bool: return v.toBool() ? "true" : "false";  // 20261031 ZJH 布尔
        case kit::JsonValue::Type::Array: {  // 20261031 ZJH 数组：逐个递归
            std::string s = "[";             // 20261031 ZJH 数组文字
            for (std::size_t i = 0; i < v.size(); ++i) s += (i ? "," : "") + rawJson(v.at(i));  // 20261031 ZJH 逐个元素，第二个起前置逗号
            return s + "]";       // 20261031 ZJH 收尾成数组
        }
        default: return "null";   // 20261020 ZJH null / 对象（结果值不会是对象）
    }
}

// 20261020 ZJH Q15f-P1（设计 2026-10-20-quartz-q15f-save-results-design R6）：宿主结果记录的 timing → MERLIC 的 processingTimes；没有计时 = null
inline std::string processingTimesJson(const kit::JsonValue& t) {
    if (!t.isObject()) return "null";   // 20261020 ZJH 没有计时（超时补的、旧宿主）：同原来写 null
    return kit::JsonObjectWriter()      // 20261031 ZJH 拼成 processingTimes 对象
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
    std::vector<std::pair<std::string, std::string>> vecValues;  // 20261020 ZJH (content/{序号}/value 的相对主题, 载荷)
};

// 20261031 ZJH 由宿主的一条结果记录算出 result 整条与每个值的主题和载荷
inline ResultTopics resultTopics(const kit::JsonValue& rec) {
    ResultTopics t;   // 20261020 ZJH 结果
    t.strRecipeId = std::to_string(rec["recipeNo"].toInt(0));  // 20261031 ZJH 配方号转成串，主题里用
    std::string strContent = "[";   // 20261020 ZJH content 数组
    const kit::JsonValue& arr = rec["values"];                 // 20261031 ZJH 宿主给的值数组
    for (std::size_t i = 0; i < arr.size(); ++i) {             // 20261031 ZJH 逐个值
        const kit::JsonValue& e = arr.at(i);                   // 20261031 ZJH 第 i 个值
        // 20261020 ZJH 值：无效 null、多值数组、单值原样
        // 20261031 ZJH valid 为假写 null，带 values 写数组，否则写 value 原文
        const std::string strValue = !e["valid"].toBool() ? std::string("null") : (e.has("values") ? rawJson(e["values"]) : rawJson(e["value"]));
        if (i) strContent += ",";  // 20261031 ZJH 第二个起前置逗号
        strContent += kit::JsonObjectWriter().str("name", e["name"].toStr()).raw("value", strValue).text();  // 20261031 ZJH content 里的一项：名字与值
        t.vecValues.emplace_back("result/content/" + std::to_string(i) + "/value", strValue);                // 20261031 ZJH 每个值另发一个当前值主题
    }
    strContent += "]";  // 20261031 ZJH 收尾成数组
    const auto strOrNull = [&rec](const char* key) {   // 20261020 ZJH 空串写 null（照 MERLIC：没给就是 null）
        const std::string& s = rec[key].toStr();       // 20261031 ZJH 取这个字段的串
        return s.empty() ? std::string("null") : kit::jsonQuote(s);  // 20261031 ZJH 空串写 null，否则加引号
    };
    t.strResult = kit::JsonObjectWriter()              // 20261031 ZJH 拼 result 整条载荷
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
    return t;  // 20261031 ZJH 交回结果的全部主题与载荷
}

// ===========================================================================
// 20261020 ZJH 错误（不 retained）
// ===========================================================================
// 20261020 ZJH 原因的第一句：到第一个「：」/「。」/ 换行为止，最多 80 字符（按 UTF-8 字符数；取舍 D-l）
inline std::string briefOf(const std::string& strWhy) {
    std::string strOut;   // 20261020 ZJH 结果
    std::size_t i = 0;    // 20261031 ZJH 读位置（字节）
    int nChars = 0;    // 20261020 ZJH 已取的字符数
    while (i < strWhy.size() && nChars < 80) {  // 20261031 ZJH 到末尾或取够 80 字符为止
        const unsigned char c = static_cast<unsigned char>(strWhy[i]);  // 20261031 ZJH 当前字符的首字节
        const std::size_t nLen = c < 0x80 ? 1 : ((c & 0xE0) == 0xC0 ? 2 : ((c & 0xF0) == 0xE0 ? 3 : 4));   // 20261020 ZJH 这个字符几个字节
        const std::string strCh = strWhy.substr(i, nLen);               // 20261031 ZJH 取出这个字符
        if (strCh == "\xEF\xBC\x9A" || strCh == "\xE3\x80\x82" || strCh == "\n" || strCh == "\r") break;   // 20261020 ZJH 「：」「。」换行
        strOut += strCh;  // 20261031 ZJH 追加
        i += nLen;        // 20261031 ZJH 跳过这个字符的字节
        ++nChars;         // 20261031 ZJH 字符数加一
    }
    return strOut;        // 20261031 ZJH 交回第一句
}

// 20261020 ZJH Q15d 评审 A-M6（取舍 D-w）：插件自己产生的错误码，占 0x2Dxx（产线的码在 0x21xx–0x28xx，不撞）。
// 原来插件拒的发 0、宿主当场拒的发 1–5：0 在很多对端眼里是「没有错」，3 也和别的码空间分不开
constexpr long long kErrActionRejected = 0x2D01;   // 20261020 ZJH 插件没执行：读不出 / 认不出 / 不支持 / 字段类型不对（cause = 认得的动作名，否则 null）
constexpr long long kErrHostRefusedBase = 0x2D10;  // 20261020 ZJH 宿主当场拒：0x2D10 + queueAction 的返回码（0x2D11 只有监视、0x2D12 实例在停、0x2D13 字段不对、0x2D14 宿主已退出、0x2D15 在途太多）
constexpr long long kErrNoAnswer = 0x2D20;         // 20261020 ZJH 动作 30 s 等不到结论（宿主事件队列满丢了 ActionDone）

// 20261020 ZJH {prefix}/error 的载荷：{"code", "severity": "Error", "cause", "brief", "message"}；cause 空 = null
inline std::string errorPayload(long long nCode, const std::string& strCause, const std::string& strWhy) {
    return kit::JsonObjectWriter()  // 20261031 ZJH 拼错误载荷
        .num("code", nCode < 0 ? 0 : (nCode > 65535 ? 65535 : nCode))
        .str("severity", "Error")
        .raw("cause", strCause.empty() ? std::string("null") : kit::jsonQuote(strCause))
        .str("brief", briefOf(strWhy))
        .str("message", strWhy)
        .text();
}

// 20261020 ZJH 按设置写出 JSON：紧凑原样，不紧凑重排缩进（MERLIC 的 Compact JSON / JSON indentation level）
inline std::string formatJson(const std::string& strCompact, const Settings& s) {
    if (s.bCompactJson) return strCompact;  // 20261031 ZJH 要紧凑：原样
    kit::JsonValue v;                       // 20261031 ZJH 解析出的值
    if (!kit::parseJson(strCompact, &v)) return strCompact;  // 20261031 ZJH 解析不了：原样
    return kit::jsonDump(v, s.nJsonIndent);                  // 20261031 ZJH 按设置的缩进重排
}

}   // namespace quartz::mqttplugin
