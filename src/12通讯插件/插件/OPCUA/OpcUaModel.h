#pragma once
// 20261020 ZJH Q15g-P2（设计 docs/superpowers/specs/2026-10-20-quartz-q15g-opcua-design.md R3–R6，取舍 G-b…G-k）：OPC UA 插件的纯逻辑（header-only）。
// 不碰 open62541、不碰宿主表：参数声明与校验、宿主状态 → 三个状态机与 SystemInfo 的值、各状态可调的方法（照 MERLIC 的表）、
// 开放结果类型 → OPC UA 内建类型、结果记录拆成值与元数据、Results 文件夹的环形、Deque 模式的队列。插件（OpcUa.cpp）与用例共用
#include "CommPluginKit.h"

#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

namespace quartz::opcua {

namespace kit = quartz::commkit;  // 20261031 ZJH 插件工具头的短别名

// ===========================================================================
// 20261020 ZJH 参数（R3）
// ===========================================================================
// 20261020 ZJH JobExecutor 的模式（照 MERLIC：Deque 缺省）
enum class Mode {
    Deque,         // 20261020 ZJH 结果进 FIFO，客户端调 DequeueResult 取一条
    FreeRunning,   // 20261020 ZJH 每条结果立即覆盖 LatestResult
    Sync,          // 20261020 ZJH StartSingleJobSync 一次调用拿结果
};

// 20261020 ZJH 设置
struct Settings {
    std::string strBind = "127.0.0.1";           // 20261020 ZJH 监听地址（只认 IPv4；0.0.0.0 = 全部网卡）
    int         nPort = 48010;                   // 20261020 ZJH 端口（MERLIC 缺省 48010；不许 < 1024）
    std::string strSystemName = "VisionSystem";  // 20261020 ZJH VisionSystem 对象的 DisplayName
    int         nResultsCount = 10;              // 20261020 ZJH Results 文件夹里最多几个结果（0 = 不建文件夹）
    bool        bShowRecipes = true;             // 20261020 ZJH 建 Recipes 文件夹
    bool        bNamedResults = false;           // 20261020 ZJH ResultContent 写「名=值」
    bool        bVisionCompanion = true;         // 20261020 ZJH 建 VisionCompanion
    Mode        eMode = Mode::Deque;             // 20261020 ZJH JobExecutor 的模式
    bool        bResultMetadata = false;         // 20261020 ZJH LatestResult / Sync 输出加 Metadata
    int         nTimeoutMs = 1000;               // 20261020 ZJH DequeueResult / StartSingleJobSync 等结果最多多久
    int         nQueueSize = 10;                 // 20261020 ZJH Deque 队列长度
    bool        bUseTimeoutArg = false;          // 20261020 ZJH 方法多一个 Timeout 入参
    bool        bUseMeasIdArg = false;           // 20261020 ZJH JobExecutor 的开始方法多一个 MeasId 入参
    bool        bUsePartIdArg = false;           // 20261020 ZJH 同上，PartId
};

// 20261020 ZJH 一个整数参数钳到 [nMin, nMax]（宿主已按声明钳过；这里兜底）
inline int clampInt(long long n, int nMin, int nMax) { return n < nMin ? nMin : (n > nMax ? nMax : static_cast<int>(n)); }

// 20261020 ZJH 实例配置 → 设置（键缺了按缺省；认不出的枚举按缺省）
inline Settings settingsOf(const kit::InstanceConfig& cfg) {
    Settings s;   // 20261020 ZJH 结果
    s.strBind = cfg.paramStr("bindAddress", "127.0.0.1");                       // 20261020 ZJH 监听地址
    s.nPort = clampInt(cfg.paramInt("port", 48010), 1, 65535);                  // 20261020 ZJH 端口（< 1024 由校验拦）
    s.strSystemName = cfg.paramStr("systemName", "VisionSystem");               // 20261020 ZJH 显示名
    if (s.strSystemName.empty()) s.strSystemName = "VisionSystem";              // 20261020 ZJH 空 = 缺省
    s.nResultsCount = clampInt(cfg.paramInt("resultsCount", 10), 0, 1000);      // 20261020 ZJH Results 文件夹条数
    s.bShowRecipes = cfg.paramBool("showRecipes", true);                        // 20261020 ZJH 配方文件夹
    s.bNamedResults = cfg.paramBool("namedResults", false);                     // 20261020 ZJH 命名结果
    s.bVisionCompanion = cfg.paramBool("visionCompanion", true);                // 20261020 ZJH VisionCompanion
    const std::string strMode = cfg.paramStr("mode", "deque");                  // 20261020 ZJH 模式的名字
    s.eMode = strMode == "freeRunning" ? Mode::FreeRunning : (strMode == "sync" ? Mode::Sync : Mode::Deque);   // 20261020 ZJH 认不出 = Deque
    s.bResultMetadata = cfg.paramBool("resultMetadata", false);                 // 20261020 ZJH 元数据
    s.nTimeoutMs = clampInt(cfg.paramInt("timeoutMs", 1000), 0, 100000);        // 20261020 ZJH 等结果的时限（≤ 100 s；Timeout 入参也钳到这里，取舍 G-l）
    s.nQueueSize = clampInt(cfg.paramInt("queueSize", 10), 0, 1000);            // 20261020 ZJH 队列长度
    s.bUseTimeoutArg = cfg.paramBool("useTimeoutArg", false);                   // 20261020 ZJH Timeout 入参
    s.bUseMeasIdArg = cfg.paramBool("useMeasIdArg", false);                     // 20261020 ZJH MeasId 入参
    s.bUsePartIdArg = cfg.paramBool("usePartIdArg", false);                     // 20261020 ZJH PartId 入参
    return s;   // 20261020 ZJH 交回
}

// 20261020 ZJH 参数声明（类别照 MERLIC：Endpoint Connection / Information Model and Interfaces / JobExecutor Interface）
inline const char* paramSpecsJson() {
    // 20261031 ZJH 返回参数声明 JSON 数组（宿主据此收拾配置、生成配置页），多段原始串相接
    return R"([{"key":"bindAddress","title":"监听地址","category":"端点","type":"text","default":"127.0.0.1","hint":"127.0.0.1 = 只本机；0.0.0.0 = 全部网卡；只认 IPv4。不加密、匿名：对外请走 VPN"},)"
           R"({"key":"port","title":"端口","category":"端点","type":"int","default":48010,"min":1024,"max":65535,"hint":"端点 opc.tcp://地址:端口；多个实例要不同端口"},)"
           R"({"key":"systemName","title":"视觉系统显示名","category":"信息模型","type":"text","default":"VisionSystem","hint":"只改 VisionSystem 对象的显示名"},)"
           R"({"key":"resultsCount","title":"Results 文件夹条数","category":"信息模型","type":"int","default":10,"min":0,"max":1000,"hint":"0 = 不建 Results 文件夹"},)"
           R"({"key":"showRecipes","title":"显示配方文件夹","category":"信息模型","type":"bool","default":true},)"
           R"({"key":"namedResults","title":"命名结果","category":"信息模型","type":"bool","default":false,"hint":"ResultContent 写「名=值」"},)"
           R"({"key":"visionCompanion","title":"启用 VisionCompanion","category":"信息模型","type":"bool","default":true},)"
           R"({"key":"mode","title":"模式","category":"JobExecutor","type":"enum","default":"deque","items":[{"value":"sync","title":"Sync（一次调用拿结果）"},{"value":"deque","title":"Deque（结果排队，出队取）"},{"value":"freeRunning","title":"FreeRunning（来一条覆盖一条）"}]},)"
           R"({"key":"resultMetadata","title":"加结果元数据","category":"JobExecutor","type":"bool","default":false},)"
           R"({"key":"timeoutMs","title":"等结果的时限","category":"JobExecutor","type":"int","default":1000,"min":0,"max":100000,"suffix":"ms"},)"
           R"({"key":"queueSize","title":"队列长度","category":"JobExecutor","type":"int","default":10,"min":0,"max":1000,"hint":"Deque 模式；满了丢最旧的"},)"
           R"({"key":"useTimeoutArg","title":"方法带 Timeout 入参","category":"JobExecutor","type":"bool","default":false},)"
           R"({"key":"useMeasIdArg","title":"开始方法带 MeasId 入参","category":"JobExecutor","type":"bool","default":false},)"
           R"({"key":"usePartIdArg","title":"开始方法带 PartId 入参","category":"JobExecutor","type":"bool","default":false}])";
}

// 20261020 ZJH 点分十进制 IPv4（四段、每段 0–255、不许前导零——同 REST 插件）
inline bool isIpv4(std::string_view s) {
    int nParts = 0;   // 20261020 ZJH 已读几段
    std::size_t i = 0;   // 20261020 ZJH 读到哪
    while (nParts < 4) {   // 20261020 ZJH 逐段
        const std::size_t nBegin = i;   // 20261020 ZJH 这一段起点
        int nValue = 0;                 // 20261020 ZJH 这一段的值
        while (i < s.size() && s[i] >= '0' && s[i] <= '9' && i - nBegin < 3) nValue = nValue * 10 + (s[i++] - '0');   // 20261020 ZJH 最多三位
        if (i == nBegin || nValue > 255) return false;   // 20261020 ZJH 空段 / 超 255
        if (i - nBegin > 1 && s[nBegin] == '0') return false;   // 20261020 ZJH 前导零（010 有人读成八进制）
        ++nParts;   // 20261020 ZJH 这一段成了
        if (nParts < 4) {   // 20261020 ZJH 前三段后面要有点
            if (i >= s.size() || s[i] != '.') return false;     // 20261031 ZJH 后面不是点：不合规
            ++i;            // 20261031 ZJH 跳过点
        }
    }
    return i == s.size();   // 20261020 ZJH 后面不许有别的
}

// 20261020 ZJH 校验：{messages, fields, disabled}
inline std::string validateJson(const kit::InstanceConfig& cfg) {
    const Settings s = settingsOf(cfg);   // 20261020 ZJH 设置
    std::vector<std::string> vecMsgs;     // 20261020 ZJH 消息
    kit::JsonObjectWriter fields;         // 20261020 ZJH 单项着色
    if (!isIpv4(s.strBind)) {   // 20261020 ZJH 地址写错：红
        // 20261031 ZJH 报错：地址不是 IPv4
        vecMsgs.push_back(kit::JsonObjectWriter().str("level", "error").str("text", "监听地址要写 IPv4（如 127.0.0.1 或 0.0.0.0）：" + s.strBind).text());
        fields.str("bindAddress", "error");  // 20261031 ZJH 标红地址字段
    } else if (s.strBind != "127.0.0.1") {   // 20261020 ZJH 对外开放：黄（不加密、匿名，取舍 G-b）
        // 20261031 ZJH 提醒：对外开放不加密、匿名
        vecMsgs.push_back(kit::JsonObjectWriter().str("level", "warning").str("text", "对外开放：OPC UA 不加密、匿名可连（本机的 open62541 没编加密），请只在隔离网络或 VPN 里用").text());
        fields.str("bindAddress", "warning");   // 20261031 ZJH 地址字段标黄
    }
    if (cfg.paramInt("port", 48010) < 1024) {   // 20261020 ZJH 同 MERLIC：不许 0–1023
        // 20261031 ZJH 报错：端口太小
        vecMsgs.push_back(kit::JsonObjectWriter().str("level", "error").str("text", "端口不能小于 1024（同 MERLIC）").text());
        fields.str("port", "error");            // 20261031 ZJH 标红端口字段
    }
    std::string strMsgs;   // 20261020 ZJH 拼成数组
    for (std::size_t i = 0; i < vecMsgs.size(); ++i) strMsgs += (i ? "," : "") + vecMsgs[i];  // 20261031 ZJH 逐条消息，第二条起前置逗号
    // 20261020 ZJH VisionCompanion 关着时 JobExecutor 一类压灰
    const std::string strDisabled = s.bVisionCompanion ? "[]" : R"(["mode","resultMetadata","timeoutMs","queueSize","useTimeoutArg","useMeasIdArg","usePartIdArg"])";
    // 20261031 ZJH 拼出 messages、fields、disabled 三项返回
    return kit::JsonObjectWriter().raw("messages", "[" + strMsgs + "]").raw("fields", fields.text()).raw("disabled", strDisabled).text();
}

// ===========================================================================
// 20261020 ZJH 状态（R4，台账 §4.3）
// ===========================================================================
// 20261020 ZJH 宿主状态 → 地址空间里各状态机的值
struct StateView {
    std::string strVision;        // 20261020 ZJH VisionStateMachine.CurrentState：Preoperational / Operational / Halted / Error
    std::string strAutomatic;     // 20261020 ZJH AutomaticModeStateMachine.CurrentState（空 = 不活动：状态码 BadStateNotActive）
    bool        bFrontend = false;   // 20261020 ZJH FrontendAccessModeStateMachine 活动（界面接管）
    std::string strCompanion;     // 20261020 ZJH SystemInfo.CurrentState.Name
    int         nCompanionId = 0;  // 20261020 ZJH SystemInfo.CurrentState.Id（台账 §4.3 的号表）
};

// 20261020 ZJH 宿主状态名（getStatus / StateChanged 的 to）+ 是否接管 → 各状态机的值
inline StateView stateViewOf(const std::string& strState, bool bTakenOver) {
    StateView v;   // 20261020 ZJH 结果
    if (bTakenOver) {   // 20261020 ZJH 界面接管 = MERLIC 的 FrontendAccess：视觉状态机进 Preoperational，自动模式不活动
        v.strVision = "Preoperational";  // 20261031 ZJH 视觉状态机退回启动中
        v.bFrontend = true;              // 20261031 ZJH 前端接管状态机活动
        v.strCompanion = "FrontendAccess";  // 20261031 ZJH SystemInfo 的状态名
        v.nCompanionId = 100;               // 20261031 ZJH SystemInfo 的状态号
        return v;                        // 20261031 ZJH 接管时自动模式不活动，直接交回
    }
    if (strState == "Initialized" || strState == "Ready" || strState == "SingleExecution" || strState == "ContinuousExecution") {   // 20261020 ZJH 运行态：Operational + 自动模式子状态
        v.strVision = "Operational";     // 20261031 ZJH 视觉状态机为运行
        v.strAutomatic = strState;       // 20261031 ZJH 自动模式子状态就是宿主状态名
        v.strCompanion = strState;       // 20261031 ZJH SystemInfo 的状态名同宿主
        // 20261031 ZJH 按子状态取号：Initialized 5、Ready 6、单次 7、连续 8
        v.nCompanionId = strState == "Initialized" ? 5 : (strState == "Ready" ? 6 : (strState == "SingleExecution" ? 7 : 8));
        return v;                        // 20261031 ZJH 交回
    }
    if (strState == "Halted") { v.strVision = "Halted"; v.strCompanion = "Halted"; v.nCompanionId = 2; return v; }   // 20261020 ZJH 停机
    if (strState == "Preoperational") { v.strVision = "Preoperational"; v.strCompanion = "Preoperational"; v.nCompanionId = 1; return v; }   // 20261020 ZJH 启动中
    v.strVision = "Error";   // 20261020 ZJH 出错（认不出的也按出错，不假装正常）
    v.strCompanion = "Error";  // 20261031 ZJH SystemInfo 的状态名
    v.nCompanionId = 3;        // 20261031 ZJH SystemInfo 的状态号
    return v;   // 20261020 ZJH 交回
}

// 20261020 ZJH 方法（R5）
enum class Method { Halt, Reset, SelectModeAutomatic, StartSingleJob, StartContinuous, Stop, Abort, PrepareRecipe, UnprepareRecipe, GetRecipeList, GetResult };

// 20261020 ZJH 这个状态下这个方法能不能调（台账 §5.1 的表；接管中一律不能，同 MERLIC FrontendAccess）
inline bool canCall(Method m, const std::string& strState, bool bTakenOver) {
    if (bTakenOver) return false;   // 20261020 ZJH 接管：都不能
    const bool bInit = strState == "Initialized", bReady = strState == "Ready";   // 20261020 ZJH 就绪前后
    const bool bSingle = strState == "SingleExecution", bCont = strState == "ContinuousExecution";   // 20261020 ZJH 运行中
    const bool bOper = bInit || bReady || bSingle || bCont;   // 20261020 ZJH Operational 的四个子状态
    switch (m) {   // 20261020 ZJH 按方法
        case Method::Abort:  // 20261031 ZJH Abort：中止
        case Method::Stop: return bSingle || bCont;                                   // 20261020 ZJH 只在运行中
        case Method::GetRecipeList:  // 20261031 ZJH GetRecipeList：查配方
        case Method::GetResult:      // 20261031 ZJH GetResult：取结果
        case Method::PrepareRecipe:  // 20261031 ZJH PrepareRecipe：准备配方
        case Method::UnprepareRecipe: return bOper;                                   // 20261020 ZJH Operational 里都行
        case Method::Halt: return strState == "Preoperational" || bOper || strState == "Error";   // 20261020 ZJH 停机后不能再停
        case Method::Reset: return bOper || strState == "Error" || strState == "Halted";        // 20261020 ZJH 启动中不能复位
        case Method::SelectModeAutomatic: return strState == "Preoperational";        // 20261020 ZJH 只在启动中
        case Method::StartSingleJob:  // 20261031 ZJH StartSingleJob：单次作业
        case Method::StartContinuous: return bReady;                                  // 20261020 ZJH 只在就绪
    }
    return false;   // 20261020 ZJH 兜底
}

// 20261020 ZJH 方法对应的宿主动作名（查询类没有动作 = 空）
inline const char* actionNameOf(Method m) {
    switch (m) {   // 20261020 ZJH 按方法
        case Method::Halt: return "Halt";  // 20261031 ZJH 停机
        case Method::Reset: return "Reset";  // 20261031 ZJH 复位
        case Method::SelectModeAutomatic: return "SelectModeAutomatic";  // 20261031 ZJH 选自动模式
        case Method::StartSingleJob: return "StartSingleJob";            // 20261031 ZJH 单次作业
        case Method::StartContinuous: return "StartContinuous";          // 20261031 ZJH 连续作业
        case Method::Stop: return "Stop";  // 20261031 ZJH 停止
        case Method::Abort: return "Abort";  // 20261031 ZJH 中止
        case Method::PrepareRecipe: return "PrepareRecipe";              // 20261031 ZJH 准备配方
        case Method::UnprepareRecipe: return "UnprepareRecipe";          // 20261031 ZJH 撤配方
        default: return "";   // 20261020 ZJH 查询类
    }
}

// ===========================================================================
// 20261020 ZJH 类型与值（R4）
// ===========================================================================
// 20261020 ZJH OPC UA 内建类型（只用到这五种）
enum class UaType { Boolean, Int16, Int32, Float, String };

// 20261020 ZJH 开放结果的 IEC 类型名 → OPC UA 内建类型（认不出的按字符串）
inline UaType uaTypeOf(const std::string& strIec) {
    if (strIec == "BOOL") return UaType::Boolean;   // 20261020 ZJH 布尔
    if (strIec == "INT") return UaType::Int16;      // 20261020 ZJH 16 位
    if (strIec == "DINT") return UaType::Int32;     // 20261020 ZJH 32 位
    if (strIec == "REAL") return UaType::Float;     // 20261020 ZJH 单精度
    return UaType::String;                          // 20261020 ZJH STRING 与认不出的
}

// 20261020 ZJH OPC UA 内建类型的名字（ResultsInfo「名字:类型」用）
inline const char* uaTypeName(UaType e) {
    switch (e) {   // 20261020 ZJH 按类型
        case UaType::Boolean: return "Boolean";  // 20261031 ZJH 布尔
        case UaType::Int16: return "Int16";      // 20261031 ZJH 16 位整数
        case UaType::Int32: return "Int32";      // 20261031 ZJH 32 位整数
        case UaType::Float: return "Float";      // 20261031 ZJH 单精度浮点
        case UaType::String: return "String";    // 20261031 ZJH 字符串
    }
    return "String";   // 20261020 ZJH 兜底
}

// 20261020 ZJH 结果区清单的一项（宿主 getLayout 的一个元素）
struct LayoutItem {
    std::string strName;   // 20261020 ZJH 名字
    UaType      eType = UaType::String;   // 20261020 ZJH 类型
};

// 20261020 ZJH 宿主 getLayout 的 JSON → 清单（坏的整份当空）
inline std::vector<LayoutItem> layoutOf(const kit::JsonValue& arr) {
    std::vector<LayoutItem> vec;   // 20261020 ZJH 结果
    for (std::size_t i = 0; i < arr.size(); ++i) {   // 20261020 ZJH 逐项
        LayoutItem it;   // 20261020 ZJH 一项
        it.strName = arr.at(i)["name"].toStr();      // 20261031 ZJH 名字
        it.eType = uaTypeOf(arr.at(i)["type"].toStr());  // 20261031 ZJH IEC 类型名转 OPC UA 类型
        vec.push_back(it);  // 20261031 ZJH 加入清单
    }
    return vec;   // 20261020 ZJH 交回
}

// 20261020 ZJH 一条结果里的一个值（按结果区清单的次序）
struct ResultValue {
    std::string    strName;            // 20261020 ZJH 名字
    UaType         eType = UaType::String;   // 20261020 ZJH 类型
    bool           bValid = false;     // 20261020 ZJH 有效（无效 = 变量 BadNoData、内容里空 Variant）
    bool           bMulti = false;     // 20261020 ZJH 多值（values 数组）
    kit::JsonValue value;              // 20261020 ZJH 单值（bMulti 时 = 数组）
};

// 20261020 ZJH 结果记录（宿主 RESULT_READY 的全文）→ 值
inline std::vector<ResultValue> resultValuesOf(const kit::JsonValue& rec) {
    std::vector<ResultValue> vec;   // 20261020 ZJH 结果
    const kit::JsonValue& arr = rec["values"];       // 20261031 ZJH 结果记录里的值数组
    for (std::size_t i = 0; i < arr.size(); ++i) {   // 20261020 ZJH 逐项
        const kit::JsonValue& e = arr.at(i);   // 20261020 ZJH 一个开放结果
        ResultValue v;   // 20261020 ZJH 一个值
        v.strName = e["name"].toStr();         // 20261031 ZJH 名字
        v.eType = uaTypeOf(e["type"].toStr());  // 20261031 ZJH IEC 类型名转 OPC UA 类型
        v.bValid = e["valid"].toBool() && (e.has("values") || !e["value"].isNull());   // 20261020 ZJH 有效但值是 null（NaN 等）也当无效
        v.bMulti = e.has("values");             // 20261031 ZJH 带 values 数组就是多值
        v.value = v.bMulti ? e["values"] : e["value"];  // 20261031 ZJH 多值取数组，单值取 value
        vec.push_back(v);                       // 20261031 ZJH 加入结果
    }
    return vec;   // 20261020 ZJH 交回
}

// 20261020 ZJH 一个 JSON 值写成文字（命名结果「名=值」用）：串原样、数照原文、布尔 true / false、数组 JSON、null 空
inline std::string valueText(const kit::JsonValue& v) {
    switch (v.type()) {   // 20261020 ZJH 按类型
        case kit::JsonValue::Type::String: return v.toStr();  // 20261031 ZJH 字符串原样
        case kit::JsonValue::Type::Number: return v.numberText();  // 20261031 ZJH 数照原文
        case kit::JsonValue::Type::Bool: return v.toBool() ? "true" : "false";  // 20261031 ZJH 布尔写 true 或 false
        case kit::JsonValue::Type::Array: return kit::jsonDump(v);              // 20261031 ZJH 数组写成 JSON
        default: return std::string();  // 20261031 ZJH null 等写空
    }
}

// 20261020 ZJH 命名结果的一项（取舍 G-g：没有 NamedResultDataType，写「名=值」；无效的值空）
inline std::string namedText(const ResultValue& v) { return v.strName + "=" + (v.bValid ? valueText(v.value) : std::string()); }

// 20261020 ZJH 结果状态名 → MERLIC ResultState 的号（Completed 1、Processing 2、Aborted 3、Failed 4；认不出 0）
inline int resultStateCode(const std::string& strState) {
    if (strState == "Completed") return 1;  // 20261031 ZJH 完成
    if (strState == "Processing") return 2;  // 20261031 ZJH 处理中
    if (strState == "Aborted") return 3;     // 20261031 ZJH 中止
    if (strState == "Failed") return 4;      // 20261031 ZJH 失败
    return 0;  // 20261031 ZJH 认不出
}

// ===========================================================================
// 20261020 ZJH 结果的去处（R4：Results 文件夹、JobExecutor 的 Deque 队列）
// ===========================================================================
// 20261020 ZJH Results 文件夹的环形：记住在文件夹里的结果号（旧的在前），满了交出被挤掉的号
class ResultRing {
public:
    explicit ResultRing(std::size_t nCap) : m_nCap(nCap) {}   // 20261020 ZJH 条数（0 = 不建文件夹）
    // 20261020 ZJH 放一条；返回被挤掉的结果号（没挤 = 0）。nCap = 0 时不收、返回 0
    unsigned push(unsigned nId) {
        if (m_nCap == 0) return 0;   // 20261020 ZJH 不建文件夹
        m_ids.push_back(nId);        // 20261020 ZJH 收下
        if (m_ids.size() <= m_nCap) return 0;   // 20261020 ZJH 没满
        const unsigned nOld = m_ids.front();    // 20261020 ZJH 最旧的
        m_ids.pop_front();                      // 20261031 ZJH 移出最旧的
        return nOld;   // 20261020 ZJH 交出去删节点
    }
    const std::deque<unsigned>& ids() const { return m_ids; }   // 20261020 ZJH 此刻在文件夹里的
    void clear() { m_ids.clear(); }                               // 20261020 ZJH 清空（起实例）

private:
    std::size_t          m_nCap;   // 20261020 ZJH 条数
    std::deque<unsigned> m_ids;    // 20261020 ZJH 结果号（旧的在前）
};

// 20261020 ZJH Deque 模式的队列（照 MERLIC：满了丢最旧、DroppedResultsCount 加一）
class ResultQueue {
public:
    explicit ResultQueue(std::size_t nCap) : m_nCap(nCap) {}   // 20261020 ZJH 长度（0 = 什么都不排，来一条丢一条）
    // 20261020 ZJH 排一条结果（宿主 RESULT_READY 的全文）
    void push(const kit::JsonValue& rec) {
        if (m_nCap == 0) { ++m_nDropped; return; }   // 20261020 ZJH 不排：算丢
        m_q.push_back(rec);   // 20261020 ZJH 排上
        if (m_q.size() > m_nCap) {   // 20261020 ZJH 满了：丢最旧的
            m_q.pop_front();         // 20261031 ZJH 移出最旧的
            ++m_nDropped;            // 20261031 ZJH 丢弃计数加一
        }
    }
    // 20261020 ZJH 取最旧的一条（空 = 假）
    bool pop(kit::JsonValue* pOut) {
        if (m_q.empty()) return false;   // 20261020 ZJH 空
        *pOut = m_q.front();             // 20261020 ZJH 交出
        m_q.pop_front();                 // 20261031 ZJH 移出队列
        return true;                     // 20261031 ZJH 取到了
    }
    std::size_t size() const { return m_q.size(); }         // 20261020 ZJH QueuedResultsCount
    unsigned    dropped() const { return m_nDropped; }       // 20261020 ZJH DroppedResultsCount
    void        clear() { m_q.clear(); m_nDropped = 0; }     // 20261020 ZJH 清空（执行器不活动了：再准备回来不先出队上一轮的旧结果）

private:
    std::size_t                m_nCap;         // 20261020 ZJH 长度
    std::deque<kit::JsonValue> m_q;            // 20261020 ZJH 排着的
    unsigned                   m_nDropped = 0;  // 20261020 ZJH 丢了几条
};

// ===========================================================================
// 20261020 ZJH 号与错误（R5、R6）
// ===========================================================================
// 20261020 ZJH 配方号的文字（取舍 G-c：配方号、作业号、结果号在 OPC UA 上都是 String）→ 数；不是 1–2^31-1 的十进制 = 假
inline bool parseId(std::string_view s, long long* pOut) {
    if (s.empty() || s.size() > 10) return false;   // 20261020 ZJH 空 / 太长
    if (s.size() > 1 && s[0] == '0') return false;  // 20261020 ZJH Q15g 评审 A：前导零不收（"03" 与 "3" 不该是两种写法）
    long long n = 0;   // 20261020 ZJH 累加
    for (const char c : s) {   // 20261020 ZJH 逐位
        if (c < '0' || c > '9') return false;   // 20261020 ZJH 不是数字
        n = n * 10 + (c - '0');                 // 20261031 ZJH 按位累加
    }
    if (n < 1 || n > 2147483647LL) return false;   // 20261020 ZJH 0 与超范围
    *pOut = n;     // 20261020 ZJH 交回
    return true;   // 20261031 ZJH 解析成功
}

// 20261020 ZJH Q15g 评审 B-M3：原因的第一句——到第一个「：」/「。」/ 换行为止，最多 80 个字符（同 MQTT 插件的 brief）
inline std::string briefOf(const std::string& strWhy) {
    std::string strOut;   // 20261020 ZJH 结果
    std::size_t i = 0;    // 20261020 ZJH 读到哪
    int nChars = 0;       // 20261020 ZJH 已取的字符数
    while (i < strWhy.size() && nChars < 80) {   // 20261020 ZJH 按 UTF-8 字符走
        const unsigned char c = static_cast<unsigned char>(strWhy[i]);  // 20261031 ZJH 当前字符的首字节
        const std::size_t nLen = c < 0x80 ? 1 : ((c & 0xE0) == 0xC0 ? 2 : ((c & 0xF0) == 0xE0 ? 3 : 4));   // 20261020 ZJH 这个字符几个字节
        const std::string strCh = strWhy.substr(i, nLen);               // 20261031 ZJH 取出这个字符
        if (strCh == "\xEF\xBC\x9A" || strCh == "\xE3\x80\x82" || strCh == "\n" || strCh == "\r") break;   // 20261020 ZJH 「：」「。」换行：第一句完了
        strOut += strCh;  // 20261031 ZJH 追加
        i += nLen;        // 20261031 ZJH 跳过这个字符的字节
        ++nChars;         // 20261031 ZJH 字符数加一
    }
    return strOut;   // 20261020 ZJH 交回
}

// 20261020 ZJH 宿主动作的结论 → 方法的 Error 输出（照 MERLIC：0 = 成功、失败 = 负的码）
inline int errorOutputOf(bool bOk, long long nCode) { return bOk ? 0 : -static_cast<int>(nCode > 0 && nCode <= 0xFFFF ? nCode : 0x2D01); }

// 20261020 ZJH 错误事件的 Severity（按码的 S 位：1 关键 900、2 错误 700、4 警告 400；别的 700）
inline int severityOfCode(long long nCode) {
    const long long nS = (nCode >> 12) & 0xF;   // 20261020 ZJH 严重级那一位
    return nS == 1 ? 900 : (nS == 4 ? 400 : 700);  // 20261031 ZJH S 位 1 为关键、4 为警告，其余按错误
}

}   // namespace quartz::opcua
