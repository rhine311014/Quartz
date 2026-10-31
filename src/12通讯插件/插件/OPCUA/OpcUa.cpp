// 20261020 ZJH Q15g-P2…P4（设计 docs/superpowers/specs/2026-10-20-quartz-q15g-opcua-design.md R2–R6，取舍 G-a…G-u）：出厂通讯插件「OPC UA」。
// open62541 服务器（只 None + 匿名、不许增删节点，取舍 G-b / G-o），地址空间照 MERLIC OPC UA 插件手搭（OpcUaSpace.h，取舍 G-c）；纯逻辑在 OpcUaModel.h。
// 一条插件线程轮流：等宿主事件（≤ 5 ms）→ 跑一轮服务器 → 取出异步方法做掉 → 查在途方法超时（取舍 G-e / G-k / G-l）。宿主表与 open62541 只在这条线程上碰
// （起实例时建树、起服务器在界面线程上做完，线程起来之后才交给它）。
// Q15g 评审修正：异步结果 5 ms 一发（G-e）、插件是唯一的超时裁判（G-l）、入参按声明核（G-p）、0 号配方（G-q）、清单就地更新（G-r）、
// 码表（G-s）、丢事件重读与状态按快照（G-t）、事件来源节点（G-u）
#include "OpcUaSpace.h"

#include <open62541/plugin/accesscontrol_default.h>   // 20261020 ZJH 只许匿名
#include <open62541/plugin/log.h>
#include <open62541/server_config_default.h>

#include <windows.h>   // 20261020 ZJH GetTickCount64

#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <exception>
#include <map>
#include <memory>
#include <new>
#include <string>
#include <thread>
#include <vector>

namespace {   // 20261020 ZJH 本文件私有（只导出 CommAbi.h 的两个符号）

namespace kit = quartz::commkit;   // 20261020 ZJH 插件工具头
namespace op = quartz::opcua;      // 20261020 ZJH OPC UA 纯逻辑与地址空间

constexpr const char* kName = "opcua";      // 20261020 ZJH 插件名
constexpr const char* kVersion = "1.0.0";   // 20261020 ZJH 插件版本
constexpr int kEventWaitMs = 5;             // 20261020 ZJH 一轮里最多等多久的宿主事件（取舍 G-k）
constexpr int kMaxEventsPerRound = 64;      // 20261020 ZJH 一轮最多处理几个宿主事件（再多先让服务器跑一轮）
constexpr unsigned long long kActionTimeoutMs = 30000;   // 20261020 ZJH 宿主动作最多等多久的 ActionDone（R5）
constexpr long long kMaxWaitMs = 100000;    // 20261020 ZJH 等结果的时限上限（设置项与 Timeout 入参都钳到这里，取舍 G-l）
constexpr double kAsyncTimeoutMs = 3600000.0;   // 20261020 ZJH 库这一侧的异步超时：1 h（插件自己的时限最长 30 s + 100 s，库只防万一；不能是 0：0 时库连结果都不发，取舍 G-l）
constexpr double kAsyncDeliverMs = 5.0;     // 20261020 ZJH 库把异步结果发给客户端的周期（缺省 1000 ms，取舍 G-e）
constexpr const char* kNsMvUri = "urn:quartz:opcua:MachineVision";     // 20261020 ZJH ns=2：标准节点的 BrowseName（取舍 G-c：Quartz 自己的 URI）
constexpr const char* kNsVcUri = "urn:quartz:opcua:VisionCompanion";   // 20261020 ZJH ns=3：VisionCompanion 的 BrowseName
constexpr int kRecentResults = 16;          // 20261020 ZJH Sync 模式：最近几条结果按作业号留着（结果先于 ActionDone 到也对得上）
constexpr const char* kZeroName = "当前方案（不在方案库）";   // 20261020 ZJH 0 号配方的名字（同 REST 插件，取舍 G-q）

// 20261020 ZJH 本插件的 Error 码（取舍 G-s：0x2D01 / 0x2D1x / 0x2D20 与 MQTT、REST 同义；0x2D21 只有本插件有）
constexpr int kErrNotExecuted = 0x2D01;      // 20261020 ZJH 插件没执行：号写错、作业参数非空、0 号配方不能准备
constexpr int kErrHostRefusedBase = 0x2D10;  // 20261020 ZJH 宿主当场拒：0x2D10 + queueAction 的返回码（0x2D12 实例在停、0x2D13 字段不对、0x2D14 宿主已退出、0x2D15 在途太多）
constexpr int kErrNoAnswer = 0x2D20;         // 20261020 ZJH 宿主动作 30 s 没结论
constexpr int kErrWaitTimeout = 0x2D21;      // 20261020 ZJH DequeueResult / StartSingleJobSync 等结果超时

// 20261020 ZJH 节点号（ns=1 的字符串，照 MERLIC 截图）
const std::string kVs = "1.VisionSystem";                                 // 20261020 ZJH 视觉系统对象
const std::string kVsm = "1.VisionSystem.VisionStateMachine";             // 20261020 ZJH 视觉状态机
const std::string kAsm = "1.VisionSystem.VisionStateMachine.AutomaticModeStateMachine";        // 20261020 ZJH 自动模式子状态机
const std::string kFsm = "1.VisionSystem.VisionStateMachine.FrontendAccessModeStateMachine";   // 20261020 ZJH 前端接管子状态机
const std::string kRm = "1.VisionSystem.RecipeManagement";                // 20261020 ZJH 配方管理
const std::string kRecipes = "1.VisionSystem.RecipeManagement.Recipes";   // 20261020 ZJH 配方文件夹
const std::string kResM = "1.VisionSystem.ResultManagement";              // 20261020 ZJH 结果管理
const std::string kResults = "1.VisionSystem.ResultManagement.Results";   // 20261020 ZJH 结果文件夹
const std::string kVc = "1.VisionCompanion";                              // 20261020 ZJH VisionCompanion（MERLIC 的号不带父路径）
const std::string kSi = "1.VisionCompanion.SystemInfo";                   // 20261020 ZJH SystemInfo
const std::string kJes = "1.VisionCompanion.JobExecutors";                // 20261020 ZJH JobExecutors 文件夹
const std::string kEvt = "1.EventTypes.";                                 // 20261020 ZJH 事件类型的号前缀

// 20261020 ZJH 一个方法节点指的是什么
enum class Target {
    StateMethod,   // 20261020 ZJH 状态机 / 配方管理的标准方法（Method 枚举）
    RecipePrepare, RecipeUnprepare,   // 20261020 ZJH 配方对象的 Prepare / Unprepare
    JeSingle, JeContinuous, JeDequeue, JeSync,   // 20261020 ZJH JobExecutor 的方法
    GetRecipes, GetResultById, GetResults,       // 20261020 ZJH 查询类
};
// 20261031 ZJH 方法节点号对应的登记：哪一类、哪个方法、哪个配方、入参类型
struct MethodRef {
    Target     eTarget = Target::StateMethod;   // 20261020 ZJH 是哪一类
    op::Method eMethod = op::Method::Halt;      // 20261020 ZJH 标准方法时是哪个
    long long  nRecipe = 0;                     // 20261020 ZJH 配方对象 / JobExecutor 的配方号
    std::vector<const UA_DataType*> vecIn;      // 20261020 ZJH 入参的类型（按位置；nullptr = 任意类型），取舍 G-p：异步方法库不核入参，插件照声明核
};

// 20261020 ZJH 一个在途的异步方法（等 ActionDone、等出队、等 Sync 的结果）
struct Pending {
    void*              pCtx = nullptr;     // 20261020 ZJH open62541 的操作上下文（回结果时原样交回）
    MethodRef          ref;                // 20261020 ZJH 哪个方法
    unsigned           nActionId = 0;      // 20261020 ZJH 在等的宿主动作号（0 = 不等动作）
    unsigned           nJobId = 0;         // 20261020 ZJH Sync：起的作业号（ActionDone 之后填）
    std::string        strRecipeOut;       // 20261020 ZJH 准备 / 卸载配方：回给客户端的配方号
    unsigned long long nDeadline = 0;      // 20261020 ZJH 截止（GetTickCount64）：等动作时 = 发起 + 30 s；等结果时 = 开始等 + 时限
    unsigned long long nHard = ~0ULL;      // 20261020 ZJH 库那一侧的截止换算过来再提前 2 s（Q15g 评审 A-S1：赶在库超时之前回）
    long long          nWaitMs = 0;        // 20261020 ZJH Sync：ActionDone 之后等结果多久（Q15g 评审 A-I5 / B-S1：两段分开计时）
    bool               bWaitResult = false;   // 20261020 ZJH 在等结果（出队 / Sync）
    std::vector<op::LayoutItem> vecLayout;  // 20261020 ZJH Sync：发起时的结果区清单（出参个数与次序按它，Q15g 评审 A-M3）
};

// 20261020 ZJH 配方表的一项
struct RecipeEntry {
    long long   nNo = 0;           // 20261020 ZJH 配方号
    std::string strName;           // 20261020 ZJH 名字
    bool        bPrepared = false;  // 20261020 ZJH 准备着
};

// 20261020 ZJH 宿主状态快照里插件要用的几项（getStatus）
struct Snap {
    std::string strState = "Preoperational";   // 20261020 ZJH 状态名
    bool        bTakenOver = false;            // 20261020 ZJH 界面接管
    long long   nRecipeNo = 0;                 // 20261020 ZJH 准备着的配方号（0 = 没有 / 不在方案库）
    long long   nJobId = 0;                    // 20261020 ZJH 跑着的作业号
    long long   nLastResult = 0;               // 20261020 ZJH 最近的结果号
};

// 20261020 ZJH 一个实例
struct OpcInst {
    const QuartzCommHostApi* pApi = nullptr;   // 20261020 ZJH 宿主表（start 到 stop 返回之间有效）
    kit::InstanceConfig      cfg;              // 20261020 ZJH 这一次起的配置
    op::Settings             set;              // 20261020 ZJH 设置
    UA_Server*               pServer = nullptr;   // 20261020 ZJH open62541 服务器
    bool                     bStarted = false;  // 20261020 ZJH run_startup 成了（Q15g 评审 A-M7：没起来就不 run_shutdown）
    UA_Logger                logger{};         // 20261020 ZJH 把库的警告 / 错误转进实例日志
    UA_UInt16                nNsMv = 2;        // 20261020 ZJH 标准 BrowseName 的命名空间号
    UA_UInt16                nNsVc = 3;        // 20261020 ZJH VisionCompanion 的命名空间号
    std::thread              thr;              // 20261020 ZJH 插件线程
    std::atomic<bool>        bStop{false};     // 20261020 ZJH 要停
    // 20261020 ZJH 宿主状态的镜像（地址空间里写的是它；可调判断另读快照，取舍 G-t）
    Snap                     snap;             // 20261020 ZJH 最近一次读到的快照
    std::string              strLatestJob;     // 20261020 ZJH 最近的作业号
    std::string              strLatestResult;  // 20261020 ZJH 最近的结果号
    std::vector<RecipeEntry> vecHostRecipes;   // 20261020 ZJH 宿主的配方表
    std::vector<RecipeEntry> vecRecipes;       // 20261020 ZJH 对外的配方表（宿主的 + 0 号，取舍 G-q）
    std::map<long long, std::string> mapBuilt;  // 20261020 ZJH 已经建了 Recipe.<号> / JobExecutor.<号> 的配方号 → 名字（增量同步用）
    long long                nPrepared = -1;   // 20261020 ZJH 地址空间里此刻写着的准备着的配方号（-1 = 没有）
    std::vector<op::LayoutItem> vecLayout;     // 20261020 ZJH 结果区清单（R1；所有执行器共用，取舍 G-r）
    std::map<long long, std::vector<op::LayoutItem>> mapJeLayout;   // 20261020 ZJH 每个执行器按哪份清单建的（Result.<i> / Sync 出参）
    // 20261020 ZJH 方法与结果的去处
    std::map<std::string, MethodRef> mapMethods;   // 20261020 ZJH 方法节点号 → 指什么
    std::vector<Pending>     vecPending;       // 20261020 ZJH 在途方法
    op::ResultRing           ring{0};          // 20261020 ZJH Results 文件夹的环形
    std::map<long long, op::ResultQueue> mapQueues;   // 20261020 ZJH Deque 模式：每个执行器一个队列
    std::deque<std::pair<unsigned, kit::JsonValue>> dqRecent;   // 20261020 ZJH Sync：最近的结果（作业号, 全文）
    UA_NodeId                evtType[7]{};     // 20261020 ZJH 事件类型（见 EventKind）
};

// 20261020 ZJH 事件类型
enum EventKind { EvStateChanged = 0, EvJobStarted, EvReady, EvRecipePrepared, EvRecipeUnprepared, EvResultReady, EvError };

void logInfo(OpcInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_INFO, s); }    // 20261020 ZJH 信息
void logWarn(OpcInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_WARN, s); }    // 20261020 ZJH 警告
void logError(OpcInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_ERROR, s); }  // 20261020 ZJH 错误
unsigned long long tickMs() { return GetTickCount64(); }   // 20261020 ZJH 单调毫秒

// 20261020 ZJH open62541 的日志 → 实例日志（只转警告及以上；信息级太多）
void uaLog(void* pCtx, UA_LogLevel eLevel, UA_LogCategory, const char* szMsg, va_list args) {
    if (eLevel < UA_LOGLEVEL_WARNING) return;   // 20261020 ZJH 调试 / 信息不要
    auto* p = static_cast<OpcInst*>(pCtx);       // 20261020 ZJH 实例
    if (!p || !p->pApi) return;                  // 20261020 ZJH 宿主表不在了（不该有）
    char sz[512];   // 20261020 ZJH 格式化
    std::vsnprintf(sz, sizeof(sz), szMsg, args);  // 20261031 ZJH 按库给的格式与参数格式化
    // 20261020 ZJH 只许匿名、不加密是已知取舍（G-b）：库每次配访问控制都打的这两条不进实例日志（不然每起一次实例刷两条警告）
    if (std::strncmp(sz, "AccessControl: Unconfigured", 27) == 0 || std::strncmp(sz, "x509 Certificate Authentication configured", 42) == 0) return;
    // 20261031 ZJH 错误级写错误，其余写警告，前缀标明来自 OPC UA 库
    kit::hostLog(p->pApi, eLevel >= UA_LOGLEVEL_ERROR ? QUARTZ_COMM_LOG_ERROR : QUARTZ_COMM_LOG_WARN, std::string("OPC UA：") + sz);
}

// 20261020 ZJH Q15g 评审 A-I3（取舍 G-o）：节点管理服务一律拒——地址空间只由插件自己建 / 删（插件走库的管理员会话，不受这四个钩子管）
UA_Boolean denyAddNode(UA_Server*, UA_AccessControl*, const UA_NodeId*, void*, const UA_AddNodesItem*) { return false; }
// 20261031 ZJH 拒绝客户端加引用
UA_Boolean denyAddReference(UA_Server*, UA_AccessControl*, const UA_NodeId*, void*, const UA_AddReferencesItem*) { return false; }
// 20261031 ZJH 拒绝客户端删节点
UA_Boolean denyDeleteNode(UA_Server*, UA_AccessControl*, const UA_NodeId*, void*, const UA_DeleteNodesItem*) { return false; }
// 20261031 ZJH 拒绝客户端删引用
UA_Boolean denyDeleteReference(UA_Server*, UA_AccessControl*, const UA_NodeId*, void*, const UA_DeleteReferencesItem*) { return false; }

// ===========================================================================
// 20261020 ZJH 宿主快照（取舍 G-t）
// ===========================================================================
// 20261020 ZJH 读宿主状态快照；读不出 = 假（宿主不会这样）
bool readSnap(OpcInst* p, Snap* pOut) {
    kit::JsonValue st;   // 20261020 ZJH 快照 JSON
    if (!kit::parseJson(kit::hostStatus(p->pApi), &st) || !st.isObject()) return false;                   // 20261031 ZJH 取不到或不是对象：读失败
    pOut->strState = st["state"].toStr().empty() ? std::string("Preoperational") : st["state"].toStr();   // 20261020 ZJH 状态名（空按启动中）
    pOut->bTakenOver = st["takenOver"].toBool();  // 20261031 ZJH 是否界面接管
    pOut->nRecipeNo = st["recipeNo"].toInt(0);    // 20261031 ZJH 准备着的配方号
    pOut->nJobId = st["jobId"].toInt(0);          // 20261031 ZJH 跑着的作业号
    pOut->nLastResult = st["lastResultId"].toInt(0);  // 20261031 ZJH 最近的结果号
    return true;   // 20261020 ZJH 读成了
}
// 20261020 ZJH 就绪 / 运行中
bool isRunState(const std::string& s) { return s == "Ready" || s == "SingleExecution" || s == "ContinuousExecution"; }
// 20261020 ZJH Q15g 评审 B-I1（取舍 G-q，同 REST 插件）：就绪 / 运行中、准备着的号是 0（方案不在方案库）——对外当成「0 号配方准备着」
bool zeroActive(const Snap& s) { return s.nRecipeNo == 0 && isRunState(s.strState); }
// 20261020 ZJH 准备着的配方号（0 = 0 号配方；-1 = 没有）
long long preparedOf(const Snap& s) { return s.nRecipeNo > 0 ? s.nRecipeNo : (zeroActive(s) ? 0 : -1); }

// ===========================================================================
// 20261020 ZJH 事件类型与事件（R6，取舍 G-d / G-u）
// ===========================================================================
// 20261020 ZJH 一个事件字段（事件类型上的 Mandatory 属性：createEvent 时才会实例化出来）
struct FieldSpec {
    const char*        szName;                            // 20261020 ZJH 字段名（ns=2 的 BrowseName）
    const UA_DataType* pType;                             // 20261020 ZJH 类型
    UA_Int32           nValueRank = UA_VALUERANK_SCALAR;  // 20261020 ZJH 标量（ResultContent 是任意秩：数组）
};

// 20261020 ZJH 建一个事件类型（BaseEventType 的子类型）及其字段
UA_NodeId addEventType(OpcInst* p, const std::string& strName, const std::vector<FieldSpec>& vecFields) {
    const std::string strId = kEvt + strName;   // 20261020 ZJH 号
    UA_ObjectTypeAttributes a = UA_ObjectTypeAttributes_default;   // 20261020 ZJH 缺省属性
    a.displayName = op::ltext(strName);         // 20261031 ZJH 显示名
    // 20261031 ZJH 建事件类型节点，作为 BaseEventType 的子类型
    UA_Server_addObjectTypeNode(p->pServer, op::sid(strId), UA_NODEID_NUMERIC(0, UA_NS0ID_BASEEVENTTYPE), UA_NODEID_NUMERIC(0, UA_NS0ID_HASSUBTYPE),
                                op::qn(p->nNsMv, strName), a, nullptr, nullptr);
    for (const FieldSpec& f : vecFields) {   // 20261020 ZJH 逐个字段
        const std::string strField = strId + "." + f.szName;   // 20261020 ZJH 字段的号
        UA_VariableAttributes va = UA_VariableAttributes_default;  // 20261031 ZJH 字段的属性
        va.displayName = op::ltext(f.szName);                      // 20261031 ZJH 显示名
        va.dataType = f.pType->typeId;  // 20261031 ZJH 数据类型
        va.valueRank = f.nValueRank;   // 20261020 ZJH 标量 / 任意秩
        // 20261031 ZJH 建字段变量，用 HasProperty 挂在事件类型下
        UA_Server_addVariableNode(p->pServer, op::sid(strField), op::sid(strId), UA_NODEID_NUMERIC(0, UA_NS0ID_HASPROPERTY), op::qn(p->nNsMv, f.szName),
                                  UA_NODEID_NUMERIC(0, UA_NS0ID_PROPERTYTYPE), va, nullptr, nullptr);
        // 20261020 ZJH Mandatory：createEvent 实例化事件时带上这个字段（客户端照类型选字段）
        UA_Server_addReference(p->pServer, op::sid(strField), UA_NODEID_NUMERIC(0, UA_NS0ID_HASMODELLINGRULE),
                               UA_EXPANDEDNODEID_NUMERIC(0, UA_NS0ID_MODELLINGRULE_MANDATORY), true);
    }
    const UA_NodeId view = op::sid(strId);   // 20261020 ZJH 视图（指向 strId）
    UA_NodeId out;                           // 20261020 ZJH 交回的（拷一份：strId 出了函数就没了；停实例时 UA_NodeId_clear）
    UA_NodeId_copy(&view, &out);             // 20261031 ZJH 深拷一份号
    return out;  // 20261031 ZJH 交回拷出的号，调用方负责释放
}

// 20261020 ZJH 事件里的一个字段值（交给 fire 写）
struct FieldValue { std::string strName; UA_Variant v; };

// 20261020 ZJH 发一个事件：来源照 MERLIC 的 SourceName（StateChanged = 视觉状态机、错误 = 视觉系统、其余 = 自动模式状态机；取舍 G-u），
// 来源节点是 VisionSystem 的子孙（HasComponent），库顺着层级引用把事件交给 VisionSystem 上的订阅（1.4.14 的传播认 Organizes / HasComponent / HasEventSource / HasNotifier）。
// Severity / Message 是标准字段；fields 由调用方给（这里释放）
void fireEvent(OpcInst* p, EventKind eKind, UA_UInt16 nSeverity, const std::string& strMessage, std::vector<FieldValue>& vecFields) {
    UA_NodeId evNode;   // 20261020 ZJH 事件节点
    if (UA_Server_createEvent(p->pServer, p->evtType[eKind], &evNode) != UA_STATUSCODE_GOOD) {   // 20261020 ZJH 建不了：放弃这一条
        for (FieldValue& f : vecFields) UA_Variant_clear(&f.v);  // 20261031 ZJH 字段值都要释放
        return;         // 20261031 ZJH 不发了
    }
    const UA_DateTime tNow = UA_DateTime_now();   // 20261020 ZJH 发的时刻（UaExpert 要求 Time 有值）
    // 20261031 ZJH 写 Time 字段
    UA_Server_writeObjectProperty_scalar(p->pServer, evNode, UA_QUALIFIEDNAME(0, const_cast<char*>("Time")), &tNow, &UA_TYPES[UA_TYPES_DATETIME]);
    // 20261031 ZJH 写 Severity 字段
    UA_Server_writeObjectProperty_scalar(p->pServer, evNode, UA_QUALIFIEDNAME(0, const_cast<char*>("Severity")), &nSeverity, &UA_TYPES[UA_TYPES_UINT16]);
    const UA_LocalizedText msg = op::ltext(strMessage);   // 20261020 ZJH 消息
    // 20261031 ZJH 写 Message 字段
    UA_Server_writeObjectProperty_scalar(p->pServer, evNode, UA_QUALIFIEDNAME(0, const_cast<char*>("Message")), &msg, &UA_TYPES[UA_TYPES_LOCALIZEDTEXT]);
    const std::string strSource = eKind == EvStateChanged ? "VisionStateMachine" : (eKind == EvError ? "VisionSystem" : "AutomaticModeStateMachine");   // 20261020 ZJH 同 MERLIC 的 SourceName
    const std::string& strOrigin = eKind == EvStateChanged ? kVsm : (eKind == EvError ? kVs : kAsm);   // 20261020 ZJH 来源节点（库写进 SourceNode）
    const UA_String src = op::uaView(strSource);  // 20261031 ZJH 来源名的视图
    // 20261031 ZJH 写 SourceName 字段
    UA_Server_writeObjectProperty_scalar(p->pServer, evNode, UA_QUALIFIEDNAME(0, const_cast<char*>("SourceName")), &src, &UA_TYPES[UA_TYPES_STRING]);
    for (FieldValue& f : vecFields) {   // 20261020 ZJH 本类型的字段
        UA_Server_writeObjectProperty(p->pServer, evNode, op::qn(p->nNsMv, f.strName), f.v);  // 20261031 ZJH 按字段名写进事件
        UA_Variant_clear(&f.v);   // 20261020 ZJH 服务器拷过了
    }
    UA_Server_triggerEvent(p->pServer, evNode, op::sid(strOrigin), nullptr, true);   // 20261020 ZJH 发出去并删掉事件节点
}

// 20261020 ZJH 字段值的小工具（拷贝进 Variant）
FieldValue fStr(const char* szName, const std::string& s) {
    FieldValue f{szName, {}};  // 20261031 ZJH 字段名，值先空
    const UA_String v = op::uaView(s);  // 20261031 ZJH 字符串视图
    UA_Variant_setScalarCopy(&f.v, &v, &UA_TYPES[UA_TYPES_STRING]);  // 20261031 ZJH 深拷进 Variant
    return f;                  // 20261031 ZJH 交回字段
}
// 20261031 ZJH LocalizedText 字段值
FieldValue fText(const char* szName, const std::string& s) {
    FieldValue f{szName, {}};  // 20261031 ZJH 字段名，值先空
    const UA_LocalizedText v = op::ltext(s);  // 20261031 ZJH 不带语言的文字视图
    UA_Variant_setScalarCopy(&f.v, &v, &UA_TYPES[UA_TYPES_LOCALIZEDTEXT]);  // 20261031 ZJH 深拷进 Variant
    return f;                  // 20261031 ZJH 交回字段
}
// 20261031 ZJH Int32 字段值
FieldValue fInt(const char* szName, UA_Int32 n) {
    FieldValue f{szName, {}};  // 20261031 ZJH 字段名，值先空
    UA_Variant_setScalarCopy(&f.v, &n, &UA_TYPES[UA_TYPES_INT32]);  // 20261031 ZJH 深拷进 Variant
    return f;                  // 20261031 ZJH 交回字段
}
// 20261031 ZJH UInt32 字段值
FieldValue fUInt(const char* szName, UA_UInt32 n) {
    FieldValue f{szName, {}};  // 20261031 ZJH 字段名，值先空
    UA_Variant_setScalarCopy(&f.v, &n, &UA_TYPES[UA_TYPES_UINT32]);  // 20261031 ZJH 深拷进 Variant
    return f;                  // 20261031 ZJH 交回字段
}
// 20261031 ZJH Double 字段值
FieldValue fDouble(const char* szName, UA_Double d) {
    FieldValue f{szName, {}};  // 20261031 ZJH 字段名，值先空
    UA_Variant_setScalarCopy(&f.v, &d, &UA_TYPES[UA_TYPES_DOUBLE]);  // 20261031 ZJH 深拷进 Variant
    return f;                  // 20261031 ZJH 交回字段
}
// 20261031 ZJH DateTime 字段值
FieldValue fTime(const char* szName, UA_DateTime t) {
    FieldValue f{szName, {}};  // 20261031 ZJH 字段名，值先空
    UA_Variant_setScalarCopy(&f.v, &t, &UA_TYPES[UA_TYPES_DATETIME]);  // 20261031 ZJH 深拷进 Variant
    return f;                  // 20261031 ZJH 交回字段
}

// ===========================================================================
// 20261020 ZJH 状态（R4：三个状态机 + SystemInfo）
// ===========================================================================
// 20261020 ZJH 把镜像里的状态写进地址空间；pFrom 非空 = 一次转换：哪个状态机变了就写哪个的 LastTransition（Q15g 评审 B-M1）
void writeState(OpcInst* p, const op::StateView* pFrom) {
    const op::StateView v = op::stateViewOf(p->snap.strState, p->snap.bTakenOver);   // 20261020 ZJH 各状态机的值
    op::writeText(p->pServer, kVsm + ".CurrentState", v.strVision);                                         // 20261020 ZJH 视觉状态机
    op::writeText(p->pServer, kAsm + ".CurrentState", v.strAutomatic, !v.strAutomatic.empty());             // 20261020 ZJH 自动模式（不活动 = BadStateNotActive）
    op::writeText(p->pServer, kFsm + ".CurrentState", v.bFrontend ? "FrontendAccess" : "", v.bFrontend);    // 20261020 ZJH 前端接管
    if (pFrom && pFrom->strVision != v.strVision) op::writeText(p->pServer, kVsm + ".LastTransition", pFrom->strVision + "To" + v.strVision);   // 20261020 ZJH 视觉状态机转了（OperationalToHalted 等）
    if (pFrom && !pFrom->strAutomatic.empty() && !v.strAutomatic.empty() && pFrom->strAutomatic != v.strAutomatic) {   // 20261020 ZJH 自动模式子状态之间转了（ReadyToSingleExecution 等）
        op::writeText(p->pServer, kAsm + ".LastTransition", pFrom->strAutomatic + "To" + v.strAutomatic);              // 20261031 ZJH 写自动模式的上一次转换
    }
    if (!p->set.bVisionCompanion) return;   // 20261020 ZJH 没有 VisionCompanion
    op::writeString(p->pServer, kSi + ".CurrentState", v.strCompanion);                                    // 20261020 ZJH 有效状态（名字）
    op::writeString(p->pServer, kSi + ".CurrentState.Name", v.strCompanion);                               // 20261020 ZJH 同 MERLIC 的子节点
    UA_Int32 nId = v.nCompanionId;                                                                          // 20261020 ZJH 号
    UA_Variant vid;  // 20261031 ZJH 状态号的 Variant
    UA_Variant_setScalar(&vid, &nId, &UA_TYPES[UA_TYPES_INT32]);  // 20261031 ZJH 只引用，写值时服务器深拷
    op::writeVar(p->pServer, kSi + ".CurrentState.Id", vid);      // 20261031 ZJH 写状态号
}

// 20261020 ZJH 读快照进镜像（作业号 / 结果号只往大里跟：事件里来的更新）
void refreshStatus(OpcInst* p) {
    Snap s;   // 20261020 ZJH 新快照
    if (!readSnap(p, &s)) return;   // 20261020 ZJH 读不出：镜像不动
    p->snap = s;                    // 20261031 ZJH 读到了：更新镜像
    if (s.nJobId > 0) p->strLatestJob = std::to_string(s.nJobId);         // 20261020 ZJH 跑着的作业
    if (s.nLastResult > 0) p->strLatestResult = std::to_string(s.nLastResult);   // 20261020 ZJH 最近结果
}

// ===========================================================================
// 20261020 ZJH 配方与 JobExecutor（R4；配方表增量同步，结果区清单就地更新，取舍 G-q / G-r）
// ===========================================================================
std::string recipeNodeOf(long long n) { return "1.Recipe." + std::to_string(n); }   // 20261020 ZJH 配方对象的号
std::string jeNodeOf(long long n) { return "1.JobExecutor." + std::to_string(n); }  // 20261020 ZJH JobExecutor 的号

// 20261020 ZJH 方法的出参：Error（Int32）
const op::ArgSpec& argError() { static const op::ArgSpec s{"Error", &UA_TYPES[UA_TYPES_INT32], UA_VALUERANK_SCALAR, "Error code. 0 = success."}; return s; }
// 20261031 ZJH 方法的出参：JobId（String）
const op::ArgSpec& argJobId() { static const op::ArgSpec s{"JobId", &UA_TYPES[UA_TYPES_STRING], UA_VALUERANK_SCALAR, "Identifier for the Job"}; return s; }

// 20261020 ZJH 方法指什么
MethodRef mref(Target eTarget, op::Method eMethod = op::Method::Halt, long long nRecipe = 0) {
    MethodRef r;   // 20261020 ZJH 结果
    r.eTarget = eTarget;  // 20261031 ZJH 哪一类
    r.eMethod = eMethod;  // 20261031 ZJH 标准方法时是哪个
    r.nRecipe = nRecipe;  // 20261031 ZJH 配方号
    return r;             // 20261031 ZJH 交回
}

// 20261020 ZJH 建一个方法节点并登记它指什么（入参类型一起记下：调用时照它核，取舍 G-p）
void addMethodReg(OpcInst* p, const std::string& strId, const std::string& strParent, UA_UInt16 nNs, const std::string& strName, const std::vector<op::ArgSpec>& vecIn,
                  const std::vector<op::ArgSpec>& vecOut, MethodRef ref, const std::string& strDesc = std::string()) {
    const UA_StatusCode rc = op::addMethod(p->pServer, strId, strParent, nNs, strName, vecIn, vecOut, strDesc);   // 20261020 ZJH 建
    if (rc != UA_STATUSCODE_GOOD) logWarn(p, "建方法 " + strId + " 不成：" + UA_StatusCode_name(rc));   // 20261020 ZJH 建不了记一笔（照样登记：调不到也无害）
    ref.vecIn.clear();  // 20261031 ZJH 入参类型按声明重填
    for (const op::ArgSpec& a : vecIn) ref.vecIn.push_back(a.pType);   // 20261020 ZJH 入参类型
    p->mapMethods[strId] = std::move(ref);  // 20261031 ZJH 登记：方法节点号到指什么
}

// 20261020 ZJH JobExecutor 方法的入参（各自开了参数才有；Q15g 评审 B-M6：Timeout 只加在出队与 Sync 上）
std::vector<op::ArgSpec> jeArgs(const OpcInst* p, bool bIds, bool bTimeout) {
    std::vector<op::ArgSpec> vec;   // 20261020 ZJH 结果
    // 20261031 ZJH 开了 MeasId 入参才加
    if (bIds && p->set.bUseMeasIdArg) vec.push_back({"MeasId", &UA_TYPES[UA_TYPES_STRING], UA_VALUERANK_SCALAR, "Measurement Id"});
    // 20261031 ZJH 开了 PartId 入参才加
    if (bIds && p->set.bUsePartIdArg) vec.push_back({"PartId", &UA_TYPES[UA_TYPES_STRING], UA_VALUERANK_SCALAR, "Part Id"});
    // 20261031 ZJH 开了 Timeout 入参且方法要它才加
    if (bTimeout && p->set.bUseTimeoutArg) vec.push_back({"Timeout", &UA_TYPES[UA_TYPES_INT32], UA_VALUERANK_SCALAR, "Timeout in ms (0..100000)"});
    return vec;  // 20261031 ZJH 交回入参描述
}

// 20261020 ZJH 两份清单一样（名字与类型逐项相同）
bool sameLayout(const std::vector<op::LayoutItem>& a, const std::vector<op::LayoutItem>& b) {
    if (a.size() != b.size()) return false;  // 20261031 ZJH 项数不同就不一样
    for (std::size_t i = 0; i < a.size(); ++i) {  // 20261031 ZJH 逐项比
        if (a[i].strName != b[i].strName || a[i].eType != b[i].eType) return false;  // 20261031 ZJH 名字或类型有一项不同就不一样
    }
    return true;  // 20261031 ZJH 完全相同
}

// 20261020 ZJH 写一个值变量：有值写值；无效写 BadNoData（同 MERLIC：这一轮没算到）
void writeValueVar(OpcInst* p, const std::string& strId, const op::ResultValue& rv) {
    UA_DataValue dv;   // 20261020 ZJH 值与状态
    UA_DataValue_init(&dv);          // 20261031 ZJH 清成空值
    op::setValueOf(&dv.value, rv);   // 20261020 ZJH 拷贝出来的值
    if (UA_Variant_isEmpty(&dv.value)) {   // 20261020 ZJH 无效 / 类型对不上
        dv.hasStatus = true;               // 20261031 ZJH 标记带状态码
        dv.status = UA_STATUSCODE_BADNODATA;  // 20261031 ZJH 没有数据
    } else {  // 20261031 ZJH 有值
        dv.hasValue = true;                   // 20261031 ZJH 标记带值
    }
    UA_Server_writeDataValue(p->pServer, op::sid(strId), dv);  // 20261031 ZJH 写进变量（值与状态码一起）
    UA_DataValue_clear(&dv);   // 20261020 ZJH 服务器拷过了
}

// 20261020 ZJH LatestResult 下的一个值变量（DisplayName = 名字，同 MERLIC；初值 BadNoData）
void addResultVar(OpcInst* p, const std::string& strJe, std::size_t i, const op::LayoutItem& it) {
    const std::string strId = strJe + ".Result." + std::to_string(i);   // 20261020 ZJH 号（i 从 0 起）
    UA_Variant vEmpty;  // 20261031 ZJH 初值：空 Variant
    UA_Variant_init(&vEmpty);                     // 20261031 ZJH 清成空
    op::addVariable(p->pServer, strId, strJe + ".LatestResult", 1, "Result." + std::to_string(i), it.strName, op::uaDataTypeOf(it.eType), vEmpty, UA_VALUERANK_ANY);   // 20261020 ZJH 多值时是数组：任意秩
    writeValueVar(p, strId, op::ResultValue{});   // 20261020 ZJH 还没有结果
}

// 20261020 ZJH Sync 的 StartSingleJobSync（输出 = 清单每项一个 + [Metadata] + Error）
void addSyncMethod(OpcInst* p, long long nRecipe) {
    const std::string strJe = jeNodeOf(nRecipe);   // 20261020 ZJH 执行器
    std::vector<op::ArgSpec> vecOut;   // 20261020 ZJH 出参
    for (const op::LayoutItem& it : p->vecLayout) vecOut.push_back({it.strName, op::uaDataTypeOf(it.eType), UA_VALUERANK_ANY, ""});   // 20261020 ZJH 多值时是数组：任意秩
    // 20261031 ZJH 开了元数据就多一个 Metadata 出参
    if (p->set.bResultMetadata) vecOut.push_back({"Metadata", &UA_TYPES[UA_TYPES_STRING], UA_VALUERANK_SCALAR, "JSON: resultId, jobId, recipeId, state, timestamp"});
    vecOut.push_back(argError());      // 20261031 ZJH 最后是 Error
    // 20261031 ZJH 建 StartSingleJobSync 方法并登记，入参带编号与时限
    addMethodReg(p, strJe + ".StartSingleJobSync", strJe, p->nNsVc, "StartSingleJobSync", jeArgs(p, true, true), vecOut, mref(Target::JeSync, op::Method::StartSingleJob, nRecipe),
                 "Starts a single job and waits for the results to arrive or an error occurs.");
}

// 20261020 ZJH 一个执行器的 LatestResult 变量 / Sync 方法跟上此刻的清单（Q15g 评审 A-I2 / B-I3：就地改，不整删重建——
// 名字类型都没变的不动、只是名字变了改 DisplayName、类型变了才删了重建；订阅采样间隔 0 的监视项挂在节点上，节点不删就不断）
void updateJeLayout(OpcInst* p, long long nRecipe) {
    std::vector<op::LayoutItem>& vecOld = p->mapJeLayout[nRecipe];   // 20261020 ZJH 上一次建的
    if (sameLayout(vecOld, p->vecLayout)) return;                    // 20261020 ZJH 没变：什么都不做
    const std::string strJe = jeNodeOf(nRecipe);                     // 20261020 ZJH 执行器
    if (p->set.eMode == op::Mode::Sync) {   // 20261020 ZJH Sync：出参随清单变，方法重建（方法不被订阅）
        op::removeNode(p->pServer, strJe + ".StartSingleJobSync");   // 20261031 ZJH 删掉旧的 Sync 方法
        addSyncMethod(p, nRecipe);          // 20261031 ZJH 按新清单重建
    } else {   // 20261020 ZJH Deque / FreeRunning：逐项对
        const std::vector<op::LayoutItem>& vecNew = p->vecLayout;   // 20261020 ZJH 新的
        const std::size_t nMax = std::max(vecOld.size(), vecNew.size());        // 20261031 ZJH 新旧清单取长的那份逐项比
        for (std::size_t i = 0; i < nMax; ++i) {   // 20261020 ZJH 第 i 项
            const std::string strId = strJe + ".Result." + std::to_string(i);   // 20261020 ZJH 号
            if (i >= vecNew.size()) { op::removeNode(p->pServer, strId); continue; }   // 20261020 ZJH 新清单短了：删多的
            if (i >= vecOld.size()) { addResultVar(p, strJe, i, vecNew[i]); continue; }   // 20261020 ZJH 新清单长了：加
            if (vecOld[i].eType != vecNew[i].eType) {   // 20261020 ZJH 类型变了：DataType 改不了，删了重建
                op::removeNode(p->pServer, strId);      // 20261031 ZJH 删旧变量
                addResultVar(p, strJe, i, vecNew[i]);   // 20261031 ZJH 按新类型重建
                continue;
            }
            if (vecOld[i].strName != vecNew[i].strName) UA_Server_writeDisplayName(p->pServer, op::sid(strId), op::ltext(vecNew[i].strName));   // 20261020 ZJH 只是改名
        }
    }
    p->mapJeLayout[nRecipe] = p->vecLayout;   // 20261020 ZJH 记下按哪份建的
}

// 20261020 ZJH 一个配方对象（Recipes 文件夹里）
void buildRecipeObject(OpcInst* p, const RecipeEntry& r) {
    const std::string strId = recipeNodeOf(r.nNo);   // 20261020 ZJH 号
    const std::string strNo = std::to_string(r.nNo);  // 20261020 ZJH 配方号的文字
    op::addObject(p->pServer, strId, kRecipes, 1, "Recipe." + strNo, "Recipe." + strNo, false);        // 20261031 ZJH 建配方对象，挂在 Recipes 文件夹下
    // 20261031 ZJH 内部号：配方号文字
    op::addStringVar(p->pServer, strId + ".InternalId", strId, p->nNsMv, "InternalId", strNo);
    op::addStringVar(p->pServer, strId + ".Description", strId, p->nNsMv, "Description", r.strName);   // 20261020 ZJH 配方名（MERLIC 在 InternalId 结构里）
    op::addBoolVar(p->pServer, strId + ".IsPrepared", strId, p->nNsMv, "IsPrepared", false);           // 20261020 ZJH 由 writePrepared 写
    UA_DateTime t = 0;   // 20261020 ZJH LastModified：同 MERLIC 填假值
    UA_Variant vt;       // 20261031 ZJH LastModified 初值 Variant
    UA_Variant_setScalar(&vt, &t, &UA_TYPES[UA_TYPES_DATETIME]);  // 20261031 ZJH 只引用，建节点时服务器深拷
    // 20261031 ZJH LastModified 变量
    op::addVariable(p->pServer, strId + ".LastModified", strId, p->nNsMv, "LastModified", "LastModified", &UA_TYPES[UA_TYPES_DATETIME], vt);
    UA_Variant vArr;   // 20261020 ZJH 空字符串数组
    UA_Variant_setArray(&vArr, UA_EMPTY_ARRAY_SENTINEL, 0, &UA_TYPES[UA_TYPES_STRING]);  // 20261031 ZJH 空数组也是数组（不是 null）
    op::addVariable(p->pServer, strId + ".ParametersInfo", strId, p->nNsMv, "ParametersInfo", "ParametersInfo", &UA_TYPES[UA_TYPES_STRING], vArr, 1);   // 20261020 ZJH 作业参数不支持：空（取舍 G-j）
    op::addVariable(p->pServer, strId + ".ResultsInfo", strId, p->nNsMv, "ResultsInfo", "ResultsInfo", &UA_TYPES[UA_TYPES_STRING], vArr, 1);         // 20261020 ZJH 「名字:类型」，准备着的那个才有
    // 20261031 ZJH Prepare 方法：出完成与否与 Error
    addMethodReg(p, strId + ".Prepare", strId, p->nNsMv, "Prepare", {}, {{"IsCompleted", &UA_TYPES[UA_TYPES_BOOLEAN], UA_VALUERANK_SCALAR, ""}, argError()},
                 mref(Target::RecipePrepare, op::Method::PrepareRecipe, r.nNo));
    // 20261031 ZJH Unprepare 方法：只出 Error
    addMethodReg(p, strId + ".Unprepare", strId, p->nNsMv, "Unprepare", {}, {argError()}, mref(Target::RecipeUnprepare, op::Method::UnprepareRecipe, r.nNo));
}

// 20261020 ZJH 一个 JobExecutor（模式不同子节点不同，台账 §4.5；Q15g 评审 B-I4：每个执行器都有自己模式的全部方法，不活动的调了回 BadNotExecutable）
void buildJobExecutor(OpcInst* p, const RecipeEntry& r) {
    const std::string strId = jeNodeOf(r.nNo);   // 20261020 ZJH 号
    const std::string strNo = std::to_string(r.nNo);  // 20261031 ZJH 配方号文字
    // 20261031 ZJH 建执行器对象，挂在 JobExecutors 文件夹下
    op::addObject(p->pServer, strId, kJes, 1, "JobExecutor." + strNo, "JobExecutor." + strNo, false);
    op::addBoolVar(p->pServer, strId + ".IsActive", strId, p->nNsVc, "IsActive", false);   // 20261020 ZJH 由 writePrepared 写
    // 20261031 ZJH 执行器所属的配方号
    op::addStringVar(p->pServer, strId + ".RecipeId", strId, p->nNsVc, "RecipeId", strNo);
    p->mapJeLayout[r.nNo] = p->vecLayout;   // 20261020 ZJH 按此刻的清单建
    if (p->set.eMode == op::Mode::Sync) { addSyncMethod(p, r.nNo); return; }   // 20261020 ZJH Sync：只有 StartSingleJobSync
    // 20261031 ZJH 单次作业方法：出 JobId 与 Error
    addMethodReg(p, strId + ".StartSingleJob", strId, p->nNsVc, "StartSingleJob", jeArgs(p, true, false), {argJobId(), argError()},
                 mref(Target::JeSingle, op::Method::StartSingleJob, r.nNo), "Start a single job for the associated recipe of this JobExecutor.");
    // 20261031 ZJH 连续作业方法：出 JobId 与 Error
    addMethodReg(p, strId + ".StartContinuousJob", strId, p->nNsVc, "StartContinuousJob", jeArgs(p, true, false), {argJobId(), argError()},
                 mref(Target::JeContinuous, op::Method::StartContinuous, r.nNo));
    // 20261031 ZJH LatestResult 文件夹
    op::addObject(p->pServer, strId + ".LatestResult", strId, p->nNsVc, "LatestResult", "LatestResult", true);
    // 20261031 ZJH 最近一条结果的测量号
    op::addStringVar(p->pServer, strId + ".LatestResult.MeasId", strId + ".LatestResult", p->nNsVc, "MeasId", "");
    // 20261031 ZJH 最近一条结果的零件号
    op::addStringVar(p->pServer, strId + ".LatestResult.PartId", strId + ".LatestResult", p->nNsVc, "PartId", "");
    // 20261031 ZJH 开了元数据才建 Metadata
    if (p->set.bResultMetadata) op::addStringVar(p->pServer, strId + ".LatestResult.Metadata", strId + ".LatestResult", p->nNsVc, "Metadata", "");
    for (std::size_t i = 0; i < p->vecLayout.size(); ++i) addResultVar(p, strId, i, p->vecLayout[i]);   // 20261020 ZJH 清单每项一个值变量
    if (p->set.eMode != op::Mode::Deque) return;   // 20261020 ZJH FreeRunning 到这里为止
    // 20261031 ZJH Deque：出队方法，只出 Error
    addMethodReg(p, strId + ".DequeueResult", strId, p->nNsVc, "DequeueResult", jeArgs(p, false, true), {argError()}, mref(Target::JeDequeue, op::Method::GetResult, r.nNo),
                 "Takes the oldest queued result into LatestResult; waits for a new one when the queue is empty.");
    // 20261031 ZJH 排着的条数
    op::addUInt32Var(p->pServer, strId + ".QueuedResultsCount", strId, p->nNsVc, "QueuedResultsCount", 0);
    // 20261031 ZJH 丢掉的条数
    op::addUInt32Var(p->pServer, strId + ".DroppedResultsCount", strId, p->nNsVc, "DroppedResultsCount", 0);
}

// 20261020 ZJH 删一个配方的对象与执行器（连同方法登记、清单记录、队列）
void removeRecipeNodes(OpcInst* p, long long n) {
    op::removeNode(p->pServer, recipeNodeOf(n));   // 20261020 ZJH 连子节点
    op::removeNode(p->pServer, jeNodeOf(n));       // 20261031 ZJH 执行器（连子节点）
    p->mapMethods.erase(recipeNodeOf(n) + ".Prepare");  // 20261031 ZJH 撤销登记：配方的 Prepare
    p->mapMethods.erase(recipeNodeOf(n) + ".Unprepare");  // 20261031 ZJH 撤销登记：配方的 Unprepare
    // 20261031 ZJH 撤销登记：执行器的各个方法
    for (const char* sz : {".StartSingleJob", ".StartContinuousJob", ".DequeueResult", ".StartSingleJobSync"}) p->mapMethods.erase(jeNodeOf(n) + sz);
    p->mapJeLayout.erase(n);  // 20261031 ZJH 删清单记录
    p->mapQueues.erase(n);    // 20261031 ZJH 删队列
}

// 20261020 ZJH 对外的配方表 = 宿主的 + 0 号（就绪 / 运行中准备着 0 号时出现；之后只要准备着的号还是 0 就留着，免得停机 / 复位一次执行器重建一次，取舍 G-q）
std::vector<RecipeEntry> effectiveRecipes(const OpcInst* p) {
    std::vector<RecipeEntry> vec;   // 20261020 ZJH 结果
    const bool bZero = zeroActive(p->snap) || (p->mapBuilt.count(0) > 0 && p->snap.nRecipeNo == 0);   // 20261020 ZJH 要不要 0 号
    if (bZero) vec.push_back(RecipeEntry{0, kZeroName, false});        // 20261031 ZJH 要就加 0 号
    for (const RecipeEntry& r : p->vecHostRecipes) vec.push_back(r);   // 20261020 ZJH 宿主的（号从 1 起）
    return vec;  // 20261031 ZJH 交回对外的配方表
}

// 20261020 ZJH 配方表增量同步（Q15g 评审 A-I2：只删没了的号、只建新来的号，其余就地改名字；整删重建会断客户端的订阅）
void syncRecipes(OpcInst* p) {
    const std::vector<RecipeEntry> vecWant = effectiveRecipes(p);   // 20261020 ZJH 要的
    for (auto it = p->mapBuilt.begin(); it != p->mapBuilt.end();) {   // 20261020 ZJH 删没了的
        const long long n = it->first;  // 20261031 ZJH 已建的号
        // 20261031 ZJH 要的表里还有这个号
        const bool bKeep = std::any_of(vecWant.begin(), vecWant.end(), [n](const RecipeEntry& r) { return r.nNo == n; });
        if (bKeep) { ++it; continue; }  // 20261031 ZJH 还要：留着
        removeRecipeNodes(p, n);        // 20261031 ZJH 删节点与登记
        it = p->mapBuilt.erase(it);     // 20261031 ZJH 从已建表移除，取下一个
    }
    for (const RecipeEntry& r : vecWant) {   // 20261020 ZJH 建新来的 / 改名字
        const auto it = p->mapBuilt.find(r.nNo);  // 20261031 ZJH 查是否已建
        if (it == p->mapBuilt.end()) {   // 20261020 ZJH 新的
            if (p->set.bShowRecipes) buildRecipeObject(p, r);  // 20261031 ZJH 开了显示配方就建配方对象
            if (p->set.bVisionCompanion) buildJobExecutor(p, r);  // 20261031 ZJH 开了 VisionCompanion 就建执行器
            p->mapBuilt[r.nNo] = r.strName;                       // 20261031 ZJH 记下已建与名字
            continue;
        }
        if (it->second != r.strName) {   // 20261020 ZJH 改名了：只改说明
            if (p->set.bShowRecipes) op::writeString(p->pServer, recipeNodeOf(r.nNo) + ".Description", r.strName);  // 20261031 ZJH 改说明变量
            it->second = r.strName;      // 20261031 ZJH 记下新名字
        }
    }
    p->vecRecipes = vecWant;   // 20261020 ZJH 记下
}

// 20261020 ZJH Deque 的两个计数写进地址空间
void writeQueueCounts(OpcInst* p, long long nRecipe) {
    if (p->set.eMode != op::Mode::Deque || !p->set.bVisionCompanion || !p->mapBuilt.count(nRecipe)) return;   // 20261020 ZJH 只有 Deque、建了执行器的有
    const auto it = p->mapQueues.find(nRecipe);   // 20261020 ZJH 这个执行器的队列（没有 = 空）
    // 20261031 ZJH 写排着的条数
    op::writeUInt32(p->pServer, jeNodeOf(nRecipe) + ".QueuedResultsCount", it == p->mapQueues.end() ? 0u : static_cast<UA_UInt32>(it->second.size()));
    // 20261031 ZJH 写丢掉的条数
    op::writeUInt32(p->pServer, jeNodeOf(nRecipe) + ".DroppedResultsCount", it == p->mapQueues.end() ? 0u : it->second.dropped());
}

// 20261020 ZJH 准备着的配方写进地址空间：IsPrepared / IsActive / PreparedRecipeIds / ResultsInfo；
// 换了（bEvents）就发 RecipeUnprepared(旧) / RecipePrepared(新)（按对外的配方表比，0 号也算；取舍 G-q），并清掉旧执行器的队列（Q15g 评审 A-M5）
void writePrepared(OpcInst* p, bool bEvents) {
    const long long nNow = p->mapBuilt.count(preparedOf(p->snap)) ? preparedOf(p->snap) : -1;   // 20261020 ZJH 此刻准备着的（没建的号当没有）
    const long long nOld = p->nPrepared;   // 20261020 ZJH 原来写着的
    std::vector<std::string> vecIds;       // 20261020 ZJH 准备着的号
    for (RecipeEntry& r : p->vecRecipes) {  // 20261031 ZJH 逐个对外配方
        r.bPrepared = r.nNo == nNow;   // 20261020 ZJH 只有一个准备着
        // 20261031 ZJH 写配方对象的 IsPrepared
        if (p->set.bShowRecipes) op::writeBool(p->pServer, recipeNodeOf(r.nNo) + ".IsPrepared", r.bPrepared);
        // 20261031 ZJH 写执行器的 IsActive
        if (p->set.bVisionCompanion) op::writeBool(p->pServer, jeNodeOf(r.nNo) + ".IsActive", r.bPrepared);
        std::vector<std::string> vecInfo;   // 20261020 ZJH 准备着的那个：结果区清单「名字:类型」
        if (r.bPrepared) {                  // 20261031 ZJH 准备着的那个
            vecIds.push_back(std::to_string(r.nNo));  // 20261031 ZJH 记进准备着的号
            // 20261031 ZJH 每项写成「名字:类型」
            for (const op::LayoutItem& it : p->vecLayout) vecInfo.push_back(it.strName + ":" + op::uaTypeName(it.eType));
        }
        // 20261031 ZJH 写配方对象的 ResultsInfo
        if (p->set.bShowRecipes) op::writeStringArray(p->pServer, recipeNodeOf(r.nNo) + ".ResultsInfo", vecInfo);
    }
    // 20261031 ZJH 写 SystemInfo 的准备着的号
    if (p->set.bVisionCompanion) op::writeStringArray(p->pServer, kSi + ".PreparedRecipeIds", vecIds);
    p->nPrepared = nNow;   // 20261020 ZJH 记下
    if (nOld == nNow) return;   // 20261020 ZJH 没换
    if (nOld >= 0) {   // 20261020 ZJH 旧的不活动了：它的队列作废（再准备回来不该先出队上一轮的旧结果）
        const auto it = p->mapQueues.find(nOld);  // 20261031 ZJH 旧执行器的队列
        if (it != p->mapQueues.end()) it->second.clear();  // 20261031 ZJH 有就清空
        writeQueueCounts(p, nOld);                // 20261031 ZJH 计数跟着归零
    }
    if (!bEvents) return;   // 20261020 ZJH 起实例：不发
    if (nOld >= 0) {   // 20261020 ZJH 先卸旧
        std::vector<FieldValue> f;  // 20261031 ZJH 事件字段
        f.push_back(fStr("RecipeId", std::to_string(nOld)));  // 20261031 ZJH 旧配方号
        fireEvent(p, EvRecipeUnprepared, 500, "RecipeUnprepared", f);  // 20261031 ZJH 发 RecipeUnprepared 事件
    }
    if (nNow >= 0) {   // 20261020 ZJH 再备新
        std::vector<FieldValue> f;  // 20261031 ZJH 事件字段
        f.push_back(fStr("RecipeId", std::to_string(nNow)));  // 20261031 ZJH 新配方号
        fireEvent(p, EvRecipePrepared, 500, "RecipePrepared", f);  // 20261031 ZJH 发 RecipePrepared 事件
    }
}

// 20261020 ZJH 读宿主配方表（JSON 数组 [{recipeNo, name, prepared}]；准备着的由快照的 recipeNo 判）
void readRecipes(OpcInst* p) {
    kit::JsonValue arr;   // 20261020 ZJH 配方表
    if (!kit::parseJson(kit::hostRecipes(p->pApi), &arr) || !arr.isArray()) return;   // 20261020 ZJH 读不出：不动
    p->vecHostRecipes.clear();                       // 20261031 ZJH 清掉旧表
    for (std::size_t i = 0; i < arr.size(); ++i) {   // 20261020 ZJH 逐项
        RecipeEntry r;  // 20261031 ZJH 一项
        r.nNo = arr.at(i)["recipeNo"].toInt(0);          // 20261031 ZJH 配方号
        r.strName = arr.at(i)["name"].toStr();           // 20261031 ZJH 配方名
        if (r.nNo > 0) p->vecHostRecipes.push_back(r);   // 20261020 ZJH 方案库的号从 1 起
    }
}

// 20261020 ZJH 读宿主结果区清单（R1：通讯 ABI 1.2 的 getLayout）；返回变没变
bool readLayout(OpcInst* p) {
    kit::JsonValue arr;   // 20261020 ZJH 清单
    if (!kit::parseJson(kit::hostLayout(p->pApi), &arr) || !arr.isArray()) return false;   // 20261020 ZJH 读不出：不动
    std::vector<op::LayoutItem> vec = op::layoutOf(arr);   // 20261020 ZJH 新的
    if (sameLayout(vec, p->vecLayout)) return false;       // 20261020 ZJH 没变
    p->vecLayout = std::move(vec);  // 20261031 ZJH 换成新清单
    return true;                    // 20261031 ZJH 变了
}

// 20261020 ZJH 结果区清单变了：每个执行器就地跟上，ResultsInfo 重写
void applyLayout(OpcInst* p) {
    if (p->set.bVisionCompanion) {  // 20261031 ZJH 开了 VisionCompanion 才有执行器
        for (const auto& pr : p->mapBuilt) updateJeLayout(p, pr.first);   // 20261020 ZJH 所有执行器共用一份（取舍 G-r）
    }
    writePrepared(p, true);   // 20261020 ZJH ResultsInfo 跟着变（准备着的没换就不发事件）
}

// ===========================================================================
// 20261020 ZJH 结果（R4：Results 文件夹、LatestResult、ResultReady 事件；取舍 G-g）
// ===========================================================================
// 20261020 ZJH 一条结果的 ResultContent（按结果里的次序；命名结果 = 「名=值」的 String 数组，否则 Variant 数组、无效的是空 Variant）
void contentOf(const OpcInst* p, const std::vector<op::ResultValue>& vals, UA_Variant* pOut) {
    UA_Variant_init(pOut);   // 20261020 ZJH 先空
    if (p->set.bNamedResults) {   // 20261020 ZJH 命名结果
        std::vector<std::string> vecText;   // 20261020 ZJH 「名=值」
        for (const op::ResultValue& v : vals) vecText.push_back(op::namedText(v));  // 20261031 ZJH 每个值写成「名=值」
        std::vector<UA_String> arr;   // 20261020 ZJH 视图（vecText 攒齐了再建：扩容不会搬走它们）
        for (const std::string& s : vecText) arr.push_back(op::uaView(s));          // 20261031 ZJH 每个串做视图
        UA_Variant_setArrayCopy(pOut, arr.empty() ? UA_EMPTY_ARRAY_SENTINEL : arr.data(), arr.size(), &UA_TYPES[UA_TYPES_STRING]);   // 20261020 ZJH 拷贝
        return;                       // 20261031 ZJH 写完
    }
    auto* pArr = static_cast<UA_Variant*>(UA_Array_new(vals.size(), &UA_TYPES[UA_TYPES_VARIANT]));   // 20261020 ZJH Variant 数组
    if (!pArr && !vals.empty()) return;   // 20261020 ZJH 分配失败：空
    for (std::size_t i = 0; i < vals.size(); ++i) op::setValueOf(&pArr[i], vals[i]);   // 20261020 ZJH 逐个值（拷贝进数组元素）
    UA_Variant_setArray(pOut, vals.empty() ? UA_EMPTY_ARRAY_SENTINEL : pArr, vals.size(), &UA_TYPES[UA_TYPES_VARIANT]);   // 20261020 ZJH 数组交给 pOut
}

// 20261020 ZJH 结果的元数据 JSON（LatestResult.Metadata / Sync 的 Metadata 出参；没有结构型，取舍 G-c）
std::string metadataOf(const kit::JsonValue& rec) {
    return kit::JsonObjectWriter()  // 20261031 ZJH 拼元数据对象
        .num("resultId", rec["resultId"].toInt(0))
        .num("jobId", rec["jobId"].toInt(0))
        .num("recipeId", rec["recipeNo"].toInt(0))
        .str("state", rec["state"].toStr())
        .raw("timestamp", rec["timestamp"].isString() ? kit::jsonQuote(rec["timestamp"].toStr()) : std::string("null"))
        .text();
}

// 20261020 ZJH 一条结果按清单对位（Q15g 评审 A-M2：按名字对，不按下标——清单换过、或结果比 LayoutChanged 先到也不会错位）：
// 每项交回对上的值，对不上 / 类型不符的交回无效值（变量写 BadNoData、Sync 出参空 Variant）
std::vector<op::ResultValue> alignedValues(const std::vector<op::LayoutItem>& vecLayout, const kit::JsonValue& rec) {
    const std::vector<op::ResultValue> vals = op::resultValuesOf(rec);   // 20261020 ZJH 结果里的值
    std::vector<bool> vecUsed(vals.size(), false);   // 20261020 ZJH 已经对给了某项（同名的按次序一一对）
    std::vector<op::ResultValue> vecOut;             // 20261020 ZJH 结果
    for (const op::LayoutItem& it : vecLayout) {     // 20261020 ZJH 逐项
        op::ResultValue rv;   // 20261020 ZJH 缺省无效
        for (std::size_t j = 0; j < vals.size(); ++j) {                  // 20261031 ZJH 在结果的值里找同名未用的
            if (vecUsed[j] || vals[j].strName != it.strName) continue;   // 20261020 ZJH 不是这一项
            vecUsed[j] = true;  // 20261031 ZJH 标为已用
            if (vals[j].eType == it.eType) rv = vals[j];   // 20261020 ZJH 类型也对：用它
            break;
        }
        vecOut.push_back(rv);  // 20261031 ZJH 加入结果（对不上的就是无效值）
    }
    return vecOut;             // 20261031 ZJH 交回与清单等长的值
}

// 20261020 ZJH 把一条结果写进它那个配方的 JobExecutor 的 LatestResult（清单每项都写：没对上的 BadNoData，不留上一件的值）
void writeLatest(OpcInst* p, long long nRecipe, const kit::JsonValue& rec) {
    if (!p->set.bVisionCompanion || p->set.eMode == op::Mode::Sync || !p->mapBuilt.count(nRecipe)) return;   // 20261020 ZJH 没有这个执行器 / Sync 没有 LatestResult
    const std::string strJe = jeNodeOf(nRecipe);   // 20261020 ZJH 执行器
    const std::vector<op::LayoutItem>& vecLayout = p->mapJeLayout[nRecipe];   // 20261020 ZJH 它按哪份清单建的
    const std::vector<op::ResultValue> vals = alignedValues(vecLayout, rec);  // 20261020 ZJH 对好位的值
    for (std::size_t i = 0; i < vals.size(); ++i) writeValueVar(p, strJe + ".Result." + std::to_string(i), vals[i]);   // 20261020 ZJH 逐项
    op::writeString(p->pServer, strJe + ".LatestResult.MeasId", rec["measId"].toStr());   // 20261020 ZJH 测量号
    op::writeString(p->pServer, strJe + ".LatestResult.PartId", rec["partId"].toStr());   // 20261020 ZJH 零件号
    if (p->set.bResultMetadata) op::writeString(p->pServer, strJe + ".LatestResult.Metadata", metadataOf(rec));   // 20261020 ZJH 元数据
}

// 20261020 ZJH Results 文件夹加一条（满了删最旧的）
void addResultNode(OpcInst* p, const kit::JsonValue& rec) {
    if (p->set.nResultsCount <= 0) return;   // 20261020 ZJH 不建文件夹
    const unsigned nId = static_cast<unsigned>(rec["resultId"].toInt(0));   // 20261020 ZJH 结果号
    if (nId == 0) return;   // 20261020 ZJH Q15g 评审 A-M1：号读不出（宿主不会这样）：不建（环形用 0 表示「没挤掉」）
    const std::string strId = "1.Result." + std::to_string(nId);            // 20261020 ZJH 节点号（同 MERLIC：客户端可以算）
    const UA_UInt16 nNs = p->nNsMv;                                          // 20261020 ZJH 标准名字
    // 20261031 ZJH 建结果对象，挂在 Results 文件夹下
    op::addObject(p->pServer, strId, kResults, 1, "Result." + std::to_string(nId), "Result." + std::to_string(nId), false);
    op::addStringVar(p->pServer, strId + ".ResultId", strId, nNs, "ResultId", std::to_string(nId));  // 20261031 ZJH 结果号
    // 20261031 ZJH 作业号
    op::addStringVar(p->pServer, strId + ".JobId", strId, nNs, "JobId", std::to_string(rec["jobId"].toInt(0)));
    // 20261031 ZJH 配方号
    op::addStringVar(p->pServer, strId + ".InternalRecipeId", strId, nNs, "InternalRecipeId", std::to_string(rec["recipeNo"].toInt(0)));
    op::addStringVar(p->pServer, strId + ".MeasId", strId, nNs, "MeasId", rec["measId"].toStr());    // 20261031 ZJH 测量号
    op::addStringVar(p->pServer, strId + ".PartId", strId, nNs, "PartId", rec["partId"].toStr());    // 20261031 ZJH 零件号
    UA_Int32 nState = op::resultStateCode(rec["state"].toStr());   // 20261020 ZJH 状态号
    UA_Variant v;  // 20261031 ZJH ResultState 初值 Variant
    UA_Variant_setScalar(&v, &nState, &UA_TYPES[UA_TYPES_INT32]);      // 20261031 ZJH 只引用，建节点时服务器深拷
    // 20261031 ZJH ResultState 变量
    op::addVariable(p->pServer, strId + ".ResultState", strId, nNs, "ResultState", "ResultState", &UA_TYPES[UA_TYPES_INT32], v);
    UA_DateTime tCreate = op::uaTimeOfIso(rec["timestamp"].toStr());   // 20261020 ZJH 出结果的时刻
    UA_Variant_setScalar(&v, &tCreate, &UA_TYPES[UA_TYPES_DATETIME]);  // 20261031 ZJH 同一个 Variant 改指出结果的时刻
    // 20261031 ZJH CreationTime 变量
    op::addVariable(p->pServer, strId + ".CreationTime", strId, nNs, "CreationTime", "CreationTime", &UA_TYPES[UA_TYPES_DATETIME], v);
    op::addBoolVar(p->pServer, strId + ".IsPartial", strId, nNs, "IsPartial", false);       // 20261020 ZJH Quartz 不交半条结果
    op::addBoolVar(p->pServer, strId + ".IsSimulated", strId, nNs, "IsSimulated", false);   // 20261020 ZJH 不标仿真
    const kit::JsonValue& t = rec["timing"];   // 20261020 ZJH 每件计时（Q15f；没有 = null）
    if (t.isObject()) {   // 20261020 ZJH 有计时：ProcessingTimes 四项
        const std::string strPt = strId + ".ProcessingTimes";  // 20261031 ZJH ProcessingTimes 对象号
        // 20261031 ZJH ProcessingTimes 对象
        op::addObject(p->pServer, strPt, strId, nNs, "ProcessingTimes", "ProcessingTimes", false);
        UA_DateTime tStart = op::uaTimeOfIso(t["execStart"].toStr()), tEnd = op::uaTimeOfIso(t["execEnd"].toStr());   // 20261020 ZJH 起止
        UA_Double dAcq = t["acqMs"].toDouble(0.0), dProc = t["procMs"].toDouble(0.0);                                 // 20261020 ZJH 两段耗时
        UA_Variant_setScalar(&v, &tStart, &UA_TYPES[UA_TYPES_DATETIME]);  // 20261031 ZJH Variant 指向开始时刻
        // 20261031 ZJH StartTime 变量
        op::addVariable(p->pServer, strPt + ".StartTime", strPt, nNs, "StartTime", "StartTime", &UA_TYPES[UA_TYPES_DATETIME], v);
        UA_Variant_setScalar(&v, &tEnd, &UA_TYPES[UA_TYPES_DATETIME]);    // 20261031 ZJH Variant 指向结束时刻
        // 20261031 ZJH EndTime 变量
        op::addVariable(p->pServer, strPt + ".EndTime", strPt, nNs, "EndTime", "EndTime", &UA_TYPES[UA_TYPES_DATETIME], v);
        UA_Variant_setScalar(&v, &dAcq, &UA_TYPES[UA_TYPES_DOUBLE]);      // 20261031 ZJH Variant 指向采集耗时
        // 20261031 ZJH AcquisitionDuration 变量
        op::addVariable(p->pServer, strPt + ".AcquisitionDuration", strPt, nNs, "AcquisitionDuration", "AcquisitionDuration", &UA_TYPES[UA_TYPES_DOUBLE], v);
        UA_Variant_setScalar(&v, &dProc, &UA_TYPES[UA_TYPES_DOUBLE]);     // 20261031 ZJH Variant 指向处理耗时
        // 20261031 ZJH ProcessingDuration 变量
        op::addVariable(p->pServer, strPt + ".ProcessingDuration", strPt, nNs, "ProcessingDuration", "ProcessingDuration", &UA_TYPES[UA_TYPES_DOUBLE], v);
    }
    UA_Variant vContent;   // 20261020 ZJH 内容
    contentOf(p, op::resultValuesOf(rec), &vContent);  // 20261031 ZJH 按设置拼结果内容（深拷贝，下面要释放）
    // 20261031 ZJH ResultContent 变量：命名结果为字符串数组，否则 Variant 数组
    op::addVariable(p->pServer, strId + ".ResultContent", strId, nNs, "ResultContent", "ResultContent",
                    p->set.bNamedResults ? &UA_TYPES[UA_TYPES_STRING] : &UA_TYPES[UA_TYPES_VARIANT], vContent, 1);
    UA_Variant_clear(&vContent);   // 20261020 ZJH 服务器拷过了
    const unsigned nOld = p->ring.push(nId);   // 20261020 ZJH 进环形；满了挤掉最旧的
    if (nOld) op::removeNode(p->pServer, "1.Result." + std::to_string(nOld));   // 20261020 ZJH 删掉挤掉的那个
}

// 20261020 ZJH ResultReady 事件
void fireResult(OpcInst* p, const kit::JsonValue& rec) {
    std::vector<FieldValue> f;   // 20261020 ZJH 字段
    f.push_back(fStr("ResultId", std::to_string(rec["resultId"].toInt(0))));  // 20261031 ZJH 结果号
    f.push_back(fStr("JobId", std::to_string(rec["jobId"].toInt(0))));        // 20261031 ZJH 作业号
    f.push_back(fStr("RecipeId", std::to_string(rec["recipeNo"].toInt(0))));  // 20261031 ZJH 配方号
    f.push_back(fInt("ResultState", op::resultStateCode(rec["state"].toStr())));  // 20261031 ZJH 结果状态号
    f.push_back(fStr("MeasId", rec["measId"].toStr()));                       // 20261031 ZJH 测量号
    f.push_back(fStr("PartId", rec["partId"].toStr()));                       // 20261031 ZJH 零件号
    const kit::JsonValue& t = rec["timing"];   // 20261020 ZJH 计时（没有：四项写 0 / 最小时刻）
    // 20261031 ZJH 开始时刻
    f.push_back(fTime("StartTime", t.isObject() ? op::uaTimeOfIso(t["execStart"].toStr()) : 0));
    // 20261031 ZJH 结束时刻
    f.push_back(fTime("EndTime", t.isObject() ? op::uaTimeOfIso(t["execEnd"].toStr()) : 0));
    // 20261031 ZJH 采集耗时（毫秒）
    f.push_back(fDouble("AcquisitionDuration", t.isObject() ? t["acqMs"].toDouble(0.0) : 0.0));
    // 20261031 ZJH 处理耗时（毫秒）
    f.push_back(fDouble("ProcessingDuration", t.isObject() ? t["procMs"].toDouble(0.0) : 0.0));
    FieldValue fc{"ResultContent", {}};   // 20261020 ZJH 内容
    contentOf(p, op::resultValuesOf(rec), &fc.v);  // 20261031 ZJH 按设置拼结果内容
    f.push_back(fc);                      // 20261031 ZJH 加入字段
    fireEvent(p, EvResultReady, 500, "ResultReady", f);  // 20261031 ZJH 发 ResultReady 事件，严重度 500
}

// ===========================================================================
// 20261020 ZJH 方法的回答（R5）
// ===========================================================================
// 20261020 ZJH 出参的小工具（拷贝进 Variant）
UA_Variant outError(int nError) { UA_Variant v; UA_Int32 n = nError; UA_Variant_setScalarCopy(&v, &n, &UA_TYPES[UA_TYPES_INT32]); return v; }
// 20261031 ZJH 出参：字符串
UA_Variant outString(const std::string& s) { UA_Variant v; UA_String str = op::uaView(s); UA_Variant_setScalarCopy(&v, &str, &UA_TYPES[UA_TYPES_STRING]); return v; }
// 20261031 ZJH 出参：布尔
UA_Variant outBool(bool b) { UA_Variant v; UA_Boolean x = b; UA_Variant_setScalarCopy(&v, &x, &UA_TYPES[UA_TYPES_BOOLEAN]); return v; }
// 20261031 ZJH 出参：无符号整数
UA_Variant outUInt(UA_UInt32 n) { UA_Variant v; UA_Variant_setScalarCopy(&v, &n, &UA_TYPES[UA_TYPES_UINT32]); return v; }
UA_Variant outEmpty() { UA_Variant v; UA_Variant_init(&v); return v; }  // 20261031 ZJH 出参：空 Variant
// 20261031 ZJH 出参：字符串数组
UA_Variant outStrings(const std::vector<std::string>& vec) {
    std::vector<UA_String> arr;   // 20261020 ZJH 视图
    for (const std::string& s : vec) arr.push_back(op::uaView(s));      // 20261031 ZJH 每个串做视图
    UA_Variant v;                 // 20261031 ZJH 出参 Variant
    UA_Variant_setArrayCopy(&v, arr.empty() ? UA_EMPTY_ARRAY_SENTINEL : arr.data(), arr.size(), &UA_TYPES[UA_TYPES_STRING]);  // 20261031 ZJH 深拷进 Variant，空数组也是数组
    return v;                     // 20261031 ZJH 交回
}

// 20261020 ZJH 回一个异步方法（出参交给结果、由这里释放；open62541 拷贝）；vecArgResults 非空 = 各入参的核对结果（BadInvalidArgument 时带，同库的同步方法）
void respond(OpcInst* p, void* pCtx, UA_StatusCode sc, std::vector<UA_Variant> vecOut, const std::vector<UA_StatusCode>& vecArgResults = {}) {
    UA_AsyncOperationResponse resp;   // 20261020 ZJH 回答
    std::memset(&resp, 0, sizeof(resp));                 // 20261031 ZJH 先全清零
    UA_CallMethodResult& r = resp.callMethodResult;      // 20261031 ZJH 方法调用的结果
    r.statusCode = sc;                // 20261031 ZJH 状态码
    if (sc == UA_STATUSCODE_GOOD && !vecOut.empty()) {   // 20261020 ZJH 成功才带出参（Bad 时 OPC UA 不带）
        r.outputArguments = static_cast<UA_Variant*>(UA_Array_new(vecOut.size(), &UA_TYPES[UA_TYPES_VARIANT]));  // 20261031 ZJH 分配出参数组
        if (r.outputArguments) {      // 20261031 ZJH 分配成功
            r.outputArgumentsSize = vecOut.size();       // 20261031 ZJH 出参个数
            for (std::size_t i = 0; i < vecOut.size(); ++i) r.outputArguments[i] = vecOut[i];   // 20261020 ZJH 所有权移进数组
            vecOut.clear();         // 20261031 ZJH 已移走，下面不再释放
        }
    }
    if (!vecArgResults.empty()) {   // 20261020 ZJH 入参核对结果
        r.inputArgumentResults = static_cast<UA_StatusCode*>(UA_Array_new(vecArgResults.size(), &UA_TYPES[UA_TYPES_STATUSCODE]));  // 20261031 ZJH 分配入参结果数组
        if (r.inputArgumentResults) {  // 20261031 ZJH 分配成功
            r.inputArgumentResultsSize = vecArgResults.size();  // 20261031 ZJH 入参结果个数
            for (std::size_t i = 0; i < vecArgResults.size(); ++i) r.inputArgumentResults[i] = vecArgResults[i];                   // 20261031 ZJH 逐个拷入参结果
        }
    }
    for (UA_Variant& v : vecOut) UA_Variant_clear(&v);   // 20261020 ZJH 没移走的（Bad / 分配失败）释放
    UA_Server_setAsyncOperationResult(p->pServer, &resp, pCtx);   // 20261020 ZJH 交回（库拷贝；5 ms 内发给客户端，取舍 G-e）
    UA_CallMethodResult_clear(&r);   // 20261020 ZJH 我们这份释放
}

// 20261020 ZJH 按方法给「失败 / 没结果」时的出参（Error 之外的都给空值，客户端照位置取）；nSyncValues = Sync 发起时清单的项数
std::vector<UA_Variant> failOutputs(OpcInst* p, const MethodRef& ref, int nError, std::size_t nSyncValues = 0) {
    std::vector<UA_Variant> v;   // 20261020 ZJH 出参
    switch (ref.eTarget) {   // 20261020 ZJH 按方法
        case Target::StateMethod:  // 20261031 ZJH 状态机上的方法
            if (ref.eMethod == op::Method::StartSingleJob || ref.eMethod == op::Method::StartContinuous) v.push_back(outString(""));   // 20261020 ZJH JobId
            if (ref.eMethod == op::Method::PrepareRecipe) { v.push_back(outString("")); v.push_back(outBool(false)); }   // 20261020 ZJH InternalIdOut、IsCompleted
            if (ref.eMethod == op::Method::UnprepareRecipe) v.push_back(outString(""));                                 // 20261020 ZJH InternalIdOut
            break;
        case Target::RecipePrepare: v.push_back(outBool(false)); break;   // 20261020 ZJH IsCompleted
        case Target::JeSingle:  // 20261031 ZJH 执行器的单次作业
        case Target::JeContinuous: v.push_back(outString("")); break;     // 20261020 ZJH JobId
        case Target::JeSync:   // 20261020 ZJH 清单每项一个空值 + [Metadata]
            for (std::size_t i = 0; i < nSyncValues; ++i) v.push_back(outEmpty());  // 20261031 ZJH 每项一个空值
            if (p->set.bResultMetadata) v.push_back(outString(""));                 // 20261031 ZJH 开了元数据再加一个空串
            break;
        case Target::GetRecipes:      // 20261031 ZJH GetRecipeListFiltered
        case Target::GetResults: v.push_back(outBool(true)); v.push_back(outUInt(0)); v.push_back(outStrings({})); break;   // 20261020 ZJH IsComplete、ResultCount、号数组
        case Target::GetResultById:   // 20261020 ZJH 七个空值
            for (int i = 0; i < 7; ++i) v.push_back(outEmpty());  // 20261031 ZJH GetResultById 的七个出参
            break;
        default: break;              // 20261031 ZJH 别的方法只有 Error
    }
    v.push_back(outError(nError));   // 20261020 ZJH Error 永远最后
    return v;                        // 20261031 ZJH 交回出参
}

// 20261020 ZJH Sync：拿到这一单的结果，回发起时清单每项的值（按名字对位）+ [Metadata] + Error 0
void respondSync(OpcInst* p, const Pending& pd, const kit::JsonValue& rec) {
    std::vector<UA_Variant> v;   // 20261020 ZJH 出参
    for (const op::ResultValue& rv : alignedValues(pd.vecLayout, rec)) {   // 20261020 ZJH 按方法声明的个数与次序
        UA_Variant e;             // 20261031 ZJH 一个值的 Variant
        op::setValueOf(&e, rv);   // 20261020 ZJH 无效 = 空 Variant
        v.push_back(e);           // 20261031 ZJH 加入出参
    }
    if (p->set.bResultMetadata) v.push_back(outString(metadataOf(rec)));  // 20261031 ZJH 开了元数据就多一个 Metadata 出参
    v.push_back(outError(0));  // 20261031 ZJH 最后是 Error 0
    respond(p, pd.pCtx, UA_STATUSCODE_GOOD, std::move(v));                // 20261031 ZJH 回答，出参交给 respond
}

// 20261020 ZJH 摘掉第 nIdx 个在途、交回它的拷贝（先拷再删：之后的回答不碰 vecPending）
Pending takePending(OpcInst* p, std::size_t nIdx) {
    Pending pd = std::move(p->vecPending[nIdx]);   // 20261020 ZJH 拿出来
    p->vecPending.erase(p->vecPending.begin() + static_cast<std::ptrdiff_t>(nIdx));  // 20261031 ZJH 从在途表删掉
    return pd;  // 20261031 ZJH 交回拷贝
}

// 20261020 ZJH 动作做完（ActionDone）：按方法回；Sync 成功了转去等结果（截止从这一刻重算，Q15g 评审 A-I5 / B-S1）
void concludeAction(OpcInst* p, std::size_t nIdx, const kit::JsonValue& ev) {
    const bool bOk = ev["ok"].toBool();  // 20261020 ZJH 成没成
    const long long nCode = ev["code"].toInt(0);   // 20261020 ZJH 宿主码
    const std::string strJob = ev["jobId"].toInt(0) > 0 ? std::to_string(ev["jobId"].toInt(0)) : std::string();   // 20261020 ZJH 起的作业号
    Pending& pd = p->vecPending[nIdx];   // 20261020 ZJH 这一个
    if (pd.ref.eTarget == Target::JeSync && bOk) {   // 20261020 ZJH Sync：作业起了，等这一单的结果
        pd.nActionId = 0;                // 20261031 ZJH 动作已有结论，不再按动作号对
        pd.nJobId = static_cast<unsigned>(ev["jobId"].toInt(0));                 // 20261031 ZJH 记下这一单的作业号
        pd.bWaitResult = true;                 // 20261031 ZJH 转去等结果
        pd.nDeadline = tickMs() + static_cast<unsigned long long>(pd.nWaitMs);   // 20261020 ZJH 等结果的时限从现在算
        for (const auto& pr : p->dqRecent) {   // 20261020 ZJH 结果比 ActionDone 先到了
            if (pr.first != pd.nJobId) continue;  // 20261031 ZJH 不是这一单：看下一条
            const Pending done = takePending(p, nIdx);  // 20261031 ZJH 摘下在途
            respondSync(p, done, pr.second);            // 20261031 ZJH 回这一单的结果
            return;  // 20261031 ZJH 已回答
        }
        return;   // 20261020 ZJH 等
    }
    std::vector<UA_Variant> v;   // 20261020 ZJH 出参（Q15g 评审 A-M10：先造出参再摘在途——造的时候出异常，在途还在，照样会超时回答）
    if (!bOk) {   // 20261020 ZJH 做不成：Error = −码
        // 20261031 ZJH 按方法造失败出参，Error 为负的宿主码
        v = failOutputs(p, pd.ref, op::errorOutputOf(false, nCode), pd.vecLayout.size());
    } else {                        // 20261031 ZJH 动作成功
        switch (pd.ref.eTarget) {   // 20261020 ZJH 按方法
            case Target::StateMethod:  // 20261031 ZJH 状态机上的方法
                // 20261031 ZJH 开始方法：出 JobId
                if (pd.ref.eMethod == op::Method::StartSingleJob || pd.ref.eMethod == op::Method::StartContinuous) v.push_back(outString(strJob));
                if (pd.ref.eMethod == op::Method::PrepareRecipe) { v.push_back(outString(pd.strRecipeOut)); v.push_back(outBool(true)); }   // 20261020 ZJH 回来时已准备好（取舍 G-e）
                // 20261031 ZJH 撤配方：出 InternalIdOut
                if (pd.ref.eMethod == op::Method::UnprepareRecipe) v.push_back(outString(pd.strRecipeOut));
                break;
            case Target::RecipePrepare: v.push_back(outBool(true)); break;  // 20261031 ZJH 配方对象的准备方法：出完成与否
            case Target::JeSingle:  // 20261031 ZJH 执行器的单次作业
            case Target::JeContinuous: v.push_back(outString(strJob)); break;  // 20261031 ZJH 执行器的连续作业：出 JobId
            default: break;         // 20261031 ZJH 别的方法只有 Error
        }
        v.push_back(outError(0));   // 20261020 ZJH 成功
    }
    const Pending done = takePending(p, nIdx);  // 20261031 ZJH 摘下在途
    respond(p, done.pCtx, UA_STATUSCODE_GOOD, std::move(v));  // 20261031 ZJH 回答：状态 Good，看 Error
}

// 20261020 ZJH 一条结果到了：Deque 在等出队的、Sync 在等这一单的
void satisfyWaiters(OpcInst* p, const kit::JsonValue& rec) {
    const long long nRecipe = rec["recipeNo"].toInt(0);   // 20261020 ZJH 这条的配方
    const unsigned nJob = static_cast<unsigned>(rec["jobId"].toInt(0));   // 20261020 ZJH 作业
    for (std::size_t i = 0; i < p->vecPending.size();) {   // 20261020 ZJH 逐个在途
        const Pending& pd = p->vecPending[i];     // 20261031 ZJH 第 i 个在途
        if (!pd.bWaitResult) { ++i; continue; }   // 20261020 ZJH 还在等动作
        if (pd.ref.eTarget == Target::JeSync && pd.nJobId == nJob) {   // 20261020 ZJH Sync：就是这一单
            const Pending done = takePending(p, i);                    // 20261031 ZJH 摘下在途
            respondSync(p, done, rec);            // 20261031 ZJH 回这一单的结果
            continue;
        }
        if (pd.ref.eTarget == Target::JeDequeue && pd.ref.nRecipe == nRecipe) {   // 20261020 ZJH 出队：这个配方来了一条
            const auto it = p->mapQueues.find(nRecipe);   // 20261020 ZJH 它的队列（结果刚进了队）
            kit::JsonValue one;   // 20261020 ZJH 出队的那条
            if (it == p->mapQueues.end() || !it->second.pop(&one)) { ++i; continue; }   // 20261020 ZJH 没进队（队列长度 0 / 不是准备着的配方）：接着等到超时
            writeLatest(p, nRecipe, one);   // 20261020 ZJH 更新 LatestResult
            writeQueueCounts(p, nRecipe);   // 20261031 ZJH 写队列计数
            const Pending done = takePending(p, i);  // 20261031 ZJH 摘下在途
            respond(p, done.pCtx, UA_STATUSCODE_GOOD, {outError(0)});  // 20261031 ZJH 回答：Error 0
            continue;
        }
        ++i;  // 20261031 ZJH 别的在途：看下一个
    }
}

// ===========================================================================
// 20261020 ZJH 宿主事件（R4、R6；取舍 G-t）
// ===========================================================================
// 20261020 ZJH 状态按快照变：写状态机、真转换了才发 StateChanged（Q15g 评审 A-M4 / B-M2：只变状态码时宿主也发事件，映射后没变就不发），
// 0 号配方随状态出现 / 准备着的跟着写
void onStatusMaybeChanged(OpcInst* p) {
    const op::StateView vFrom = op::stateViewOf(p->snap.strState, p->snap.bTakenOver);   // 20261020 ZJH 变之前
    refreshStatus(p);                                                                      // 20261020 ZJH 读快照（事件里的 to 可能已经旧了）
    const op::StateView vTo = op::stateViewOf(p->snap.strState, p->snap.bTakenOver);     // 20261020 ZJH 变之后
    const bool bChanged = vFrom.strCompanion != vTo.strCompanion || vFrom.strVision != vTo.strVision || vFrom.strAutomatic != vTo.strAutomatic;   // 20261020 ZJH 真变了
    writeState(p, bChanged ? &vFrom : nullptr);  // 20261031 ZJH 写状态机，真变了带上变之前的值
    if (bChanged) {   // 20261020 ZJH 同 MERLIC：FromState / ToState 是 LocalizedText
        std::vector<FieldValue> f;               // 20261031 ZJH 事件字段
        f.push_back(fText("FromState", vFrom.strCompanion));  // 20261031 ZJH 从哪个状态
        f.push_back(fText("ToState", vTo.strCompanion));      // 20261031 ZJH 到哪个状态
        fireEvent(p, EvStateChanged, 500, "StateChanged", f);  // 20261031 ZJH 发 StateChanged 事件，严重度 500
    }
    if (p->set.bVisionCompanion) {   // 20261020 ZJH 最近号（丢过事件时从快照补）
        op::writeString(p->pServer, kSi + ".LatestJobId", p->strLatestJob);  // 20261031 ZJH 最近作业号
        op::writeString(p->pServer, kSi + ".LatestResultId", p->strLatestResult);  // 20261031 ZJH 最近结果号
    }
    syncRecipes(p);          // 20261020 ZJH 0 号配方可能出现 / 消失
    writePrepared(p, true);  // 20261020 ZJH 准备着的可能换了
}

// 20261031 ZJH 处理一个宿主事件，返回假 = 收到 Shutdown
bool handleHostEvent(OpcInst* p, int nType, const char* szJson) {
    if (nType == QUARTZ_COMM_EVENT_SHUTDOWN) return false;   // 20261020 ZJH 宿主要停：收尾
    kit::JsonValue ev;   // 20261020 ZJH 载荷
    if (!kit::parseJson(szJson, &ev) || !ev.isObject()) return true;   // 20261020 ZJH 读不出：跳过（宿主不会发）
    if (ev["dropped"].toInt(0) > 0) {   // 20261020 ZJH Q15g 评审 A-I1 / B-I2：丢过事件——状态、配方表、清单可能停在旧值：全部重读（同 MQTT）
        // 20261031 ZJH 告警丢了多少事件，然后全部重读
        logWarn(p, "事件队列满丢了 " + std::to_string(ev["dropped"].toInt(0)) + " 个事件（可能有结果没进地址空间）：重读状态、配方表与结果区清单");
        readRecipes(p);                 // 20261031 ZJH 重读配方表
        if (readLayout(p)) applyLayout(p);  // 20261031 ZJH 清单换了就让执行器跟上
        onStatusMaybeChanged(p);            // 20261031 ZJH 重读状态并写进地址空间
    }
    switch (nType) {   // 20261020 ZJH 按类型
        case QUARTZ_COMM_EVENT_STATE_CHANGED:     // 20261020 ZJH 状态 / 接管变了
        case QUARTZ_COMM_EVENT_RECIPE_PREPARED:   // 20261020 ZJH 准备 / 卸载：准备着的号在快照里（事件由 writePrepared 按差别发，0 号也算）
        case QUARTZ_COMM_EVENT_RECIPE_UNPREPARED:  // 20261031 ZJH 卸载配方
            onStatusMaybeChanged(p);               // 20261031 ZJH 按快照刷状态与准备着的配方
            break;
        case QUARTZ_COMM_EVENT_READY: {   // 20261020 ZJH 回到就绪
            std::vector<FieldValue> f;    // 20261031 ZJH 事件字段
            // 20261031 ZJH JobId：刚结束的作业号，没有就空
            f.push_back(fStr("JobId", ev["jobId"].toInt(0) > 0 ? std::to_string(ev["jobId"].toInt(0)) : std::string()));
            fireEvent(p, EvReady, 500, "Ready", f);  // 20261031 ZJH 发 Ready 事件
            break;
        }
        case QUARTZ_COMM_EVENT_RECIPES_CHANGED:   // 20261020 ZJH 配方表变了：增量同步
            readRecipes(p);                       // 20261031 ZJH 重读配方表
            syncRecipes(p);                       // 20261031 ZJH 按配方表建 / 删配方节点
            writePrepared(p, true);               // 20261031 ZJH 准备着的配方可能变了
            break;
        case QUARTZ_COMM_EVENT_LAYOUT_CHANGED:   // 20261020 ZJH 结果区清单换了：执行器就地跟上（取舍 G-r）
            if (readLayout(p)) applyLayout(p);   // 20261031 ZJH 清单换了就让执行器跟上
            break;
        case QUARTZ_COMM_EVENT_JOB_STARTED: {   // 20261020 ZJH 作业开始
            p->strLatestJob = std::to_string(ev["jobId"].toInt(0));  // 20261031 ZJH 记最近作业号
            // 20261031 ZJH 写 SystemInfo 的最近作业号
            if (p->set.bVisionCompanion) op::writeString(p->pServer, kSi + ".LatestJobId", p->strLatestJob);
            std::vector<FieldValue> f;          // 20261031 ZJH 事件字段
            f.push_back(fStr("JobId", p->strLatestJob));             // 20261031 ZJH 作业号
            f.push_back(fStr("RecipeId", std::to_string(ev["recipeNo"].toInt(0))));  // 20261031 ZJH 配方号
            f.push_back(fStr("MeasId", ev["measId"].toStr()));                       // 20261031 ZJH 测量号
            f.push_back(fStr("PartId", ev["partId"].toStr()));                       // 20261031 ZJH 零件号
            fireEvent(p, EvJobStarted, 500, "JobStarted", f);                        // 20261031 ZJH 发 JobStarted 事件
            break;
        }
        case QUARTZ_COMM_EVENT_RESULT_READY: {   // 20261020 ZJH 一条结果
            const long long nRecipe = ev["recipeNo"].toInt(0);   // 20261020 ZJH 配方
            p->strLatestResult = std::to_string(ev["resultId"].toInt(0));  // 20261031 ZJH 记最近结果号
            // 20261031 ZJH 写 SystemInfo 的最近结果号
            if (p->set.bVisionCompanion) op::writeString(p->pServer, kSi + ".LatestResultId", p->strLatestResult);
            addResultNode(p, ev);   // 20261020 ZJH Results 文件夹
            if (p->set.bVisionCompanion) {   // 20261020 ZJH JobExecutor 按模式
                if (p->set.eMode == op::Mode::FreeRunning) writeLatest(p, nRecipe, ev);   // 20261020 ZJH 来一条覆盖一条
                if (p->set.eMode == op::Mode::Deque && p->mapBuilt.count(nRecipe) && nRecipe == p->nPrepared) {   // 20261020 ZJH 进准备着的那个执行器的队（Q15g 评审 A-M5：别的号不排）
                    p->mapQueues.try_emplace(nRecipe, static_cast<std::size_t>(p->set.nQueueSize)).first->second.push(ev);   // 20261020 ZJH 满了丢最旧
                    writeQueueCounts(p, nRecipe);       // 20261031 ZJH 写队列计数
                }
                if (p->set.eMode == op::Mode::Sync) {   // 20261020 ZJH 按作业号留几条
                    p->dqRecent.emplace_back(static_cast<unsigned>(ev["jobId"].toInt(0)), ev);  // 20261031 ZJH 记下作业号与结果
                    while (p->dqRecent.size() > static_cast<std::size_t>(kRecentResults)) p->dqRecent.pop_front();  // 20261031 ZJH 只留最近几条
                }
                satisfyWaiters(p, ev);   // 20261020 ZJH 在等的出队 / Sync
            }
            fireResult(p, ev);   // 20261020 ZJH ResultReady 事件
            break;
        }
        case QUARTZ_COMM_EVENT_ERROR: {   // 20261020 ZJH 产线的错误（取舍 G-d：普通事件，不要确认）
            const long long nCode = ev["code"].toInt(0);   // 20261020 ZJH 码
            const std::string strWhy = ev["why"].toStr();  // 20261020 ZJH 原因
            std::vector<FieldValue> f;                     // 20261031 ZJH 事件字段
            f.push_back(fUInt("Code", static_cast<UA_UInt32>(nCode > 0 ? nCode : 0)));  // 20261031 ZJH 错误码，负的写 0
            f.push_back(fStr("Brief", op::briefOf(strWhy)));   // 20261020 ZJH 第一句（Q15g 评审 B-M3：同 MQTT 的 brief）
            f.push_back(fStr("Message", strWhy));              // 20261031 ZJH 完整原因
            f.push_back(fStr("Cause", ev["source"].toStr()));  // 20261020 ZJH 发起来源（Ui / Plc …；与 MQTT 的 cause 不同义，见对接说明 §6）
            // 20261031 ZJH 发错误事件，严重度按码的 S 位定
            fireEvent(p, EvError, static_cast<UA_UInt16>(op::severityOfCode(nCode)), strWhy, f);
            break;
        }
        case QUARTZ_COMM_EVENT_ACTION_DONE: {   // 20261020 ZJH 我们发的动作做完了
            const unsigned nAction = static_cast<unsigned>(ev["actionId"].toInt(0));   // 20261020 ZJH 动作号
            for (std::size_t i = 0; i < p->vecPending.size(); ++i) {                   // 20261031 ZJH 找发这个动作的在途
                // 20261031 ZJH 号对上就按动作结论回答
                if (p->vecPending[i].nActionId == nAction && nAction != 0) { concludeAction(p, i, ev); break; }
            }
            break;
        }
        default: break;   // 20261020 ZJH 别的不管
    }
    return true;   // 20261020 ZJH 接着来
}

// ===========================================================================
// 20261020 ZJH 异步方法（R5，取舍 G-e / G-p）
// ===========================================================================
// 20261020 ZJH 入参核对（取舍 G-p，口径同库对同步方法的 checkAdjustArguments）：个数不对 BadArgumentsMissing / BadTooManyArguments；
// 类型不对 / 字符串不是 UTF-8 → BadInvalidArgument（逐个入参的结果一起回）。空 Variant 一律放行 = 没填（客户端常这样表示「可空」）
bool checkArgs(OpcInst* p, void* pCtx, const MethodRef& ref, const UA_CallMethodRequest& req) {
    if (req.inputArgumentsSize < ref.vecIn.size()) { respond(p, pCtx, UA_STATUSCODE_BADARGUMENTSMISSING, {}); return false; }   // 20261020 ZJH 少了
    if (req.inputArgumentsSize > ref.vecIn.size()) { respond(p, pCtx, UA_STATUSCODE_BADTOOMANYARGUMENTS, {}); return false; }  // 20261020 ZJH 多了
    std::vector<UA_StatusCode> vecRes(ref.vecIn.size(), UA_STATUSCODE_GOOD);   // 20261020 ZJH 各个入参的结果
    bool bAllOk = true;   // 20261020 ZJH 都对
    for (std::size_t i = 0; i < ref.vecIn.size(); ++i) {   // 20261020 ZJH 逐个
        const UA_Variant& v = req.inputArguments[i];             // 20261031 ZJH 第 i 个入参
        if (!ref.vecIn[i] || UA_Variant_isEmpty(&v)) continue;   // 20261020 ZJH 任意类型 / 没填
        if (!UA_Variant_hasScalarType(&v, ref.vecIn[i])) { vecRes[i] = UA_STATUSCODE_BADTYPEMISMATCH; bAllOk = false; continue; }   // 20261020 ZJH 类型不对（不做隐式转换：Int32 的配方号不当成 String）
        if (ref.vecIn[i] == &UA_TYPES[UA_TYPES_STRING] && !kit::isValidUtf8(op::stdOf(*static_cast<const UA_String*>(v.data)))) {   // 20261020 ZJH Q15g 评审 A-M6：不是 UTF-8 拼不进动作 JSON
            vecRes[i] = UA_STATUSCODE_BADINVALIDARGUMENT;        // 20261031 ZJH 不是 UTF-8：这个入参标为无效
            bAllOk = false;  // 20261031 ZJH 记下有错
        }
    }
    if (!bAllOk) respond(p, pCtx, UA_STATUSCODE_BADINVALIDARGUMENT, {}, vecRes);  // 20261031 ZJH 有错就回 BadInvalidArgument，带各入参的结果
    return bAllOk;  // 20261031 ZJH 都对才往下做
}

// 20261020 ZJH 入参第 i 个的字符串（没有 / 空 Variant = 空；类型已经核过）
std::string argStr(const UA_CallMethodRequest& req, std::size_t i) {
    // 20261031 ZJH 没有这个入参或不是字符串：空
    if (i >= req.inputArgumentsSize || !UA_Variant_hasScalarType(&req.inputArguments[i], &UA_TYPES[UA_TYPES_STRING])) return std::string();
    return op::stdOf(*static_cast<const UA_String*>(req.inputArguments[i].data));  // 20261031 ZJH 拷出字符串
}
// 20261020 ZJH 入参第 i 个的整数（Int32 / UInt32；没有 / 空 Variant = 缺省）
long long argInt(const UA_CallMethodRequest& req, std::size_t i, long long nDef) {
    if (i >= req.inputArgumentsSize) return nDef;  // 20261031 ZJH 没有这个入参：缺省
    const UA_Variant& v = req.inputArguments[i];   // 20261031 ZJH 第 i 个入参
    // 20261031 ZJH Int32：直接取
    if (UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_INT32])) return *static_cast<const UA_Int32*>(v.data);
    // 20261031 ZJH UInt32：直接取
    if (UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_UINT32])) return *static_cast<const UA_UInt32*>(v.data);
    return nDef;  // 20261031 ZJH 别的类型或空：缺省
}
// 20261020 ZJH 等结果的时限钳到 [0, 100 s]（Q15g 评审 A-S1：入参不经 int、不绕过上限）
long long clampWait(long long n) { return n < 0 ? 0 : (n > kMaxWaitMs ? kMaxWaitMs : n); }
// 20261020 ZJH 配方号的文字：1 起的十进制，或 0 号配方准备着时的 "0"
bool parseRecipe(const OpcInst* p, const std::string& s, long long* pOut) {
    if (s == "0" && zeroActive(p->snap)) { *pOut = 0; return true; }   // 20261020 ZJH 0 号（取舍 G-q）
    return op::parseId(s, pOut);  // 20261031 ZJH 按 1 起的十进制解析
}

// 20261020 ZJH 一个要排给宿主的动作
struct ActionReq {
    std::string strAction;            // 20261020 ZJH 动作名
    bool        bRecipe = false;      // 20261020 ZJH 带配方号
    long long   nRecipe = 0;          // 20261020 ZJH 配方号（0 号配方也带：宿主核对）
    std::string strMeas;              // 20261020 ZJH 测量号
    std::string strPart;              // 20261020 ZJH 零件号
    std::string strRecipeOut;         // 20261020 ZJH 准备 / 卸载：回给客户端的配方号
    long long   nWaitMs = 0;          // 20261020 ZJH Sync：ActionDone 之后等结果多久
};

// 20261020 ZJH 排一个宿主动作；被拒就直接回（Error = −(0x2D10 + 被拒码)，同 MQTT 的 0x2D11…0x2D15）
void queueHostAction(OpcInst* p, void* pCtx, const MethodRef& ref, const ActionReq& a, unsigned long long nHard) {
    kit::JsonObjectWriter w;   // 20261020 ZJH 动作 JSON
    w.str("action", a.strAction);  // 20261031 ZJH 动作名
    if (a.bRecipe) w.num("recipeId", a.nRecipe);  // 20261031 ZJH 带配方号就写上
    if (!a.strMeas.empty()) w.str("measId", a.strMeas);  // 20261031 ZJH 带测量号就写上
    if (!a.strPart.empty()) w.str("partId", a.strPart);  // 20261031 ZJH 带零件号就写上
    unsigned nActionId = 0;   // 20261020 ZJH 宿主给的号
    char szErr[256] = {};     // 20261031 ZJH 宿主拒绝时的原因
    // 20261031 ZJH 把动作交给宿主排队
    const int rc = p->pApi->queueAction(p->pApi->pCtx, w.text().c_str(), &nActionId, szErr, static_cast<int>(sizeof(szErr)));
    if (rc != 0) {   // 20261020 ZJH 当场被拒
        // 20261031 ZJH 回 Error 为负的 0x2D10 加被拒码
        respond(p, pCtx, UA_STATUSCODE_GOOD, failOutputs(p, ref, -(kErrHostRefusedBase + rc), ref.eTarget == Target::JeSync ? p->mapJeLayout[ref.nRecipe].size() : 0));
        return;   // 20261031 ZJH 已回答
    }
    Pending pd;   // 20261020 ZJH 在途
    pd.pCtx = pCtx;  // 20261031 ZJH OPC UA 的回答上下文
    pd.ref = ref;    // 20261031 ZJH 是哪个方法
    pd.nActionId = nActionId;                     // 20261031 ZJH 宿主给的动作号，ActionDone 按它对
    pd.strRecipeOut = a.strRecipeOut;             // 20261031 ZJH 回给客户端的配方号
    pd.nDeadline = tickMs() + kActionTimeoutMs;   // 20261020 ZJH 先只管动作（Sync 等结果的时限在 ActionDone 时另算）
    pd.nHard = nHard;  // 20261031 ZJH 库那一侧的硬截止
    pd.nWaitMs = a.nWaitMs;                       // 20261031 ZJH Sync：之后等结果多久
    if (ref.eTarget == Target::JeSync) pd.vecLayout = p->mapJeLayout[ref.nRecipe];   // 20261020 ZJH 出参按方法此刻声明的清单
    p->vecPending.push_back(std::move(pd));       // 20261031 ZJH 记入在途
}

// 20261020 ZJH 做一个异步方法调用（nHard：库那一侧的截止换算成单调毫秒、提前 2 s）
void dispatchCall(OpcInst* p, const UA_CallMethodRequest& req, void* pCtx, unsigned long long nHard) {
    const std::string strMethod = req.methodId.identifierType == UA_NODEIDTYPE_STRING ? op::stdOf(req.methodId.identifier.string) : std::string();   // 20261020 ZJH 方法号
    const auto it = p->mapMethods.find(strMethod);   // 20261020 ZJH 指什么
    if (it == p->mapMethods.end()) { respond(p, pCtx, UA_STATUSCODE_BADMETHODINVALID, {}); return; }   // 20261020 ZJH 不认识（节点刚被删掉）
    const MethodRef ref = it->second;   // 20261020 ZJH 拷一份（map 可能在下面被改）
    if (!checkArgs(p, pCtx, ref, req)) return;   // 20261020 ZJH 入参不对（已回）
    const bool bQuery = ref.eTarget == Target::GetRecipes || ref.eTarget == Target::GetResultById || ref.eTarget == Target::GetResults || ref.eTarget == Target::JeDequeue;   // 20261020 ZJH 不发动作的
    if (!bQuery && !(p->pApi->nAccess & QUARTZ_COMM_ACCESS_CONTROL)) { respond(p, pCtx, UA_STATUSCODE_BADUSERACCESSDENIED, {}); return; }   // 20261020 ZJH 只有监视权限
    // 20261020 ZJH 状态不对：BadNotExecutable（照 MERLIC 的表；接管中一律不能）。按此刻的快照判，不按事件镜像（取舍 G-t：镜像可能还没跟上 / 丢过事件）
    Snap now = p->snap;   // 20261020 ZJH 读不出就用镜像
    readSnap(p, &now);    // 20261031 ZJH 按此刻的宿主状态刷快照
    // 20261031 ZJH 按哪个方法判可调：查配方按 GetRecipeList，各种取结果按 GetResult，其余按自身
    const op::Method eCheck = ref.eTarget == Target::GetRecipes ? op::Method::GetRecipeList
                              : (ref.eTarget == Target::GetResultById || ref.eTarget == Target::GetResults || ref.eTarget == Target::JeDequeue) ? op::Method::GetResult
                                                                                                                                                  : ref.eMethod;
    // 20261031 ZJH 此刻状态下不许调：回 BadNotExecutable
    if (!op::canCall(eCheck, now.strState, now.bTakenOver)) { respond(p, pCtx, UA_STATUSCODE_BADNOTEXECUTABLE, {}); return; }
    const bool bJe = ref.eTarget == Target::JeSingle || ref.eTarget == Target::JeContinuous || ref.eTarget == Target::JeDequeue || ref.eTarget == Target::JeSync;   // 20261020 ZJH JobExecutor 的
    if (bJe && preparedOf(now) != ref.nRecipe) { respond(p, pCtx, UA_STATUSCODE_BADNOTEXECUTABLE, {}); return; }   // 20261020 ZJH 执行器不活动：什么都不许（同 MERLIC）
    switch (ref.eTarget) {   // 20261020 ZJH 按方法
        case Target::StateMethod: {  // 20261031 ZJH 状态机上的方法
            if (ref.eMethod == op::Method::StartSingleJob || ref.eMethod == op::Method::StartContinuous) {   // 20261020 ZJH [MeasId, PartId, RecipeId, ProductId, Parameters]
                const UA_Variant& vParams = req.inputArguments[4];   // 20261020 ZJH 作业参数（个数已核）
                if (!UA_Variant_isEmpty(&vParams) && !(vParams.arrayLength == 0 && !UA_Variant_isScalar(&vParams))) {   // 20261020 ZJH 非空：不支持（取舍 G-j）
                    // 20261031 ZJH 回 Error 未执行
                    respond(p, pCtx, UA_STATUSCODE_GOOD, failOutputs(p, ref, -kErrNotExecuted));
                    return;    // 20261031 ZJH 已回答
                }
                ActionReq a;   // 20261020 ZJH 动作
                a.strAction = op::actionNameOf(ref.eMethod);    // 20261031 ZJH 宿主动作名
                a.strMeas = argStr(req, 0);                     // 20261031 ZJH 测量号
                a.strPart = argStr(req, 1);                     // 20261031 ZJH 零件号
                const std::string strRecipe = argStr(req, 2);   // 20261020 ZJH 带了配方号就核对（宿主比对准备着的）
                if (!strRecipe.empty()) {                       // 20261031 ZJH 带了配方号
                    // 20261031 ZJH 配方号不合规：回 Error 未执行
                    if (!parseRecipe(p, strRecipe, &a.nRecipe)) { respond(p, pCtx, UA_STATUSCODE_GOOD, failOutputs(p, ref, -kErrNotExecuted)); return; }
                    a.bRecipe = true;  // 20261031 ZJH 交宿主核对
                }
                queueHostAction(p, pCtx, ref, a, nHard);  // 20261031 ZJH 排给宿主
                return;                // 20261031 ZJH 已排
            }
            if (ref.eMethod == op::Method::PrepareRecipe || ref.eMethod == op::Method::UnprepareRecipe) {   // 20261020 ZJH [ExternalId, InternalIdIn]
                const std::string strId = !argStr(req, 0).empty() ? argStr(req, 0) : argStr(req, 1);   // 20261020 ZJH 两个给一个（同 MERLIC 不区分）
                ActionReq a;  // 20261031 ZJH 动作
                a.strAction = op::actionNameOf(ref.eMethod);      // 20261031 ZJH 宿主动作名
                if (ref.eMethod == op::Method::PrepareRecipe) {   // 20261020 ZJH 准备：必须给 1 起的号（0 号不在方案库，准备不了）
                    // 20261031 ZJH 号不合规：回 Error 未执行
                    if (!op::parseId(strId, &a.nRecipe)) { respond(p, pCtx, UA_STATUSCODE_GOOD, failOutputs(p, ref, -kErrNotExecuted)); return; }
                    a.bRecipe = true;  // 20261031 ZJH 带配方号
                    a.strRecipeOut = std::to_string(a.nRecipe);   // 20261031 ZJH 回给客户端的号
                } else if (!strId.empty()) {   // 20261020 ZJH 卸载给了号：核
                    // 20261031 ZJH 号不合规：回 Error 未执行
                    if (!parseRecipe(p, strId, &a.nRecipe)) { respond(p, pCtx, UA_STATUSCODE_GOOD, failOutputs(p, ref, -kErrNotExecuted)); return; }
                    a.bRecipe = true;  // 20261031 ZJH 带配方号
                    a.strRecipeOut = std::to_string(a.nRecipe);  // 20261031 ZJH 回给客户端的号
                } else {   // 20261020 ZJH 卸载没给号：卸此刻准备着的，InternalIdOut 回它（Q15g 评审 B-M4）
                    a.strRecipeOut = preparedOf(now) >= 0 ? std::to_string(preparedOf(now)) : std::string();  // 20261031 ZJH 有准备着的就回它的号，否则空
                }
                queueHostAction(p, pCtx, ref, a, nHard);  // 20261031 ZJH 排给宿主
                return;  // 20261031 ZJH 已排
            }
            if (ref.eMethod == op::Method::Stop || ref.eMethod == op::Method::Abort) {   // 20261020 ZJH [Cause, CauseDescription]：非 0 / 有说明就记一笔（照 MERLIC，Q15g 评审 B-M4）
                const long long nCause = argInt(req, 0, 0);  // 20261031 ZJH 停止原因码
                const std::string strDesc = argStr(req, 1);  // 20261031 ZJH 停止原因说明
                // 20261031 ZJH 有原因就记一条信息日志
                if (nCause != 0 || !strDesc.empty()) logInfo(p, std::string("客户端") + (ref.eMethod == op::Method::Stop ? "停止" : "中止") + "（Cause " + std::to_string(nCause) + "）：" + strDesc);
            }
            ActionReq a;   // 20261020 ZJH Halt / Reset / SelectModeAutomatic / Stop / Abort
            a.strAction = op::actionNameOf(ref.eMethod);  // 20261031 ZJH 宿主动作名
            queueHostAction(p, pCtx, ref, a, nHard);      // 20261031 ZJH 排给宿主
            return;                     // 20261031 ZJH 已排
        }
        case Target::RecipePrepare: {   // 20261020 ZJH 配方对象自己的方法：号就是这个对象的
            if (ref.nRecipe <= 0) { respond(p, pCtx, UA_STATUSCODE_GOOD, failOutputs(p, ref, -kErrNotExecuted)); return; }   // 20261020 ZJH 0 号不在方案库：准备不了
            ActionReq a;                // 20261031 ZJH 动作
            a.strAction = "PrepareRecipe";  // 20261031 ZJH 宿主动作名
            a.bRecipe = true;               // 20261031 ZJH 带配方号
            a.nRecipe = ref.nRecipe;        // 20261031 ZJH 就是这个配方对象的号
            a.strRecipeOut = std::to_string(ref.nRecipe);  // 20261031 ZJH 回给客户端的号
            queueHostAction(p, pCtx, ref, a, nHard);       // 20261031 ZJH 排给宿主
            return;  // 20261031 ZJH 已排
        }
        case Target::RecipeUnprepare: {                    // 20261031 ZJH 配方对象的撤销方法
            ActionReq a;  // 20261031 ZJH 动作
            a.strAction = "UnprepareRecipe";               // 20261031 ZJH 宿主动作名
            a.bRecipe = true;  // 20261031 ZJH 带配方号
            a.nRecipe = ref.nRecipe;                       // 20261031 ZJH 就是这个配方对象的号
            a.strRecipeOut = std::to_string(ref.nRecipe);  // 20261031 ZJH 回给客户端的号
            queueHostAction(p, pCtx, ref, a, nHard);       // 20261031 ZJH 排给宿主
            return;  // 20261031 ZJH 已排
        }
        case Target::JeSingle:   // 20261031 ZJH 执行器的单次作业
        case Target::JeContinuous:  // 20261031 ZJH 执行器的连续作业
        case Target::JeSync: {   // 20261020 ZJH [MeasId?][PartId?]（Sync 再 [Timeout?]）：位置随开关，个数已核
            std::size_t k = 0;   // 20261020 ZJH 入参位置
            ActionReq a;         // 20261031 ZJH 动作
            a.strAction = ref.eTarget == Target::JeContinuous ? "StartContinuous" : "StartSingleJob";  // 20261031 ZJH 连续用 StartContinuous，单次与 Sync 用 StartSingleJob
            a.bRecipe = true;   // 20261020 ZJH 执行器的配方号一定带（0 号也带：宿主核对，换型途中不会跑错配方）
            a.nRecipe = ref.nRecipe;  // 20261031 ZJH 执行器所属的配方号
            if (p->set.bUseMeasIdArg) a.strMeas = argStr(req, k++);  // 20261031 ZJH 开了 MeasId 入参就按位置取
            if (p->set.bUsePartIdArg) a.strPart = argStr(req, k++);  // 20261031 ZJH 开了 PartId 入参就按位置取
            if (ref.eTarget == Target::JeSync) a.nWaitMs = clampWait(p->set.bUseTimeoutArg ? argInt(req, k++, p->set.nTimeoutMs) : p->set.nTimeoutMs);   // 20261020 ZJH 等结果的时限
            queueHostAction(p, pCtx, ref, a, nHard);                 // 20261031 ZJH 排给宿主
            return;                 // 20261031 ZJH 已排
        }
        case Target::JeDequeue: {   // 20261020 ZJH [Timeout?]：队里有就取，没有等到新结果或超时
            const auto itQ = p->mapQueues.find(ref.nRecipe);   // 20261020 ZJH 它的队列
            kit::JsonValue one;   // 20261020 ZJH 最旧的一条
            if (itQ != p->mapQueues.end() && itQ->second.pop(&one)) {   // 20261020 ZJH 有：更新 LatestResult、回
                writeLatest(p, ref.nRecipe, one);                       // 20261031 ZJH 用出队的这条更新 LatestResult
                writeQueueCounts(p, ref.nRecipe);                       // 20261031 ZJH 写队列计数
                respond(p, pCtx, UA_STATUSCODE_GOOD, {outError(0)});    // 20261031 ZJH 回答：Error 0
                return;   // 20261031 ZJH 已回答
            }
            const long long nTimeout = clampWait(p->set.bUseTimeoutArg ? argInt(req, 0, p->set.nTimeoutMs) : p->set.nTimeoutMs);   // 20261020 ZJH 时限
            Pending pd;   // 20261020 ZJH 等
            pd.pCtx = pCtx;  // 20261031 ZJH 回答上下文
            pd.ref = ref;    // 20261031 ZJH 是哪个方法
            pd.bWaitResult = true;  // 20261031 ZJH 等的是结果，不是动作
            pd.nDeadline = tickMs() + static_cast<unsigned long long>(nTimeout);  // 20261031 ZJH 等到什么时候
            pd.nHard = nHard;       // 20261031 ZJH 库那一侧的硬截止
            p->vecPending.push_back(std::move(pd));  // 20261031 ZJH 记入在途
            return;                  // 20261031 ZJH 等新结果或超时
        }
        case Target::GetRecipes: {   // 20261020 ZJH [ExternalId, IsPrepared(0 否 / 1 是 / 2 不论), MaxResults, StartIndex]（取舍 G-f）
            const std::string strExt = argStr(req, 0);  // 20261031 ZJH 按号过滤（空 = 不论）
            // 20261031 ZJH 按位置取入参：准备状态过滤、条数上限、起始下标
            const long long nPrep = argInt(req, 1, 2), nMax = argInt(req, 2, 0), nStart = argInt(req, 3, 0);
            std::vector<std::string> vecAll;   // 20261020 ZJH 过滤后的
            for (const RecipeEntry& r : p->vecRecipes) {  // 20261031 ZJH 逐个配方过滤
                if (!strExt.empty() && strExt != std::to_string(r.nNo)) continue;   // 20261020 ZJH 按号
                if (nPrep == 0 && r.bPrepared) continue;                            // 20261020 ZJH 只要没准备的
                if (nPrep == 1 && !r.bPrepared) continue;                           // 20261020 ZJH 只要准备着的
                vecAll.push_back(std::to_string(r.nNo));  // 20261031 ZJH 留下配方号文字
            }
            std::vector<std::string> vecPage;   // 20261020 ZJH 这一页
            // 20261031 ZJH 从起始下标起取一页，上限 0 = 不限
            for (std::size_t i = static_cast<std::size_t>(nStart < 0 ? 0 : nStart); i < vecAll.size() && (nMax <= 0 || vecPage.size() < static_cast<std::size_t>(nMax)); ++i) vecPage.push_back(vecAll[i]);
            const bool bComplete = static_cast<std::size_t>(nStart < 0 ? 0 : nStart) + vecPage.size() >= vecAll.size();   // 20261020 ZJH 取完了没有
            // 20261031 ZJH 回：取完没有、总数、这一页的配方号、Error 0
            respond(p, pCtx, UA_STATUSCODE_GOOD, {outBool(bComplete), outUInt(static_cast<UA_UInt32>(vecAll.size())), outStrings(vecPage), outError(0)});
            return;                  // 20261031 ZJH 已回答
        }
        case Target::GetResults: {   // 20261020 ZJH [ResultState(0 = 不论), JobId, MaxResults, StartIndex]（宿主留最近 100 条）
            // 20261031 ZJH 按位置取入参：状态过滤、条数上限、起始下标
            const long long nState = argInt(req, 0, 0), nMax = argInt(req, 2, 0), nStart = argInt(req, 3, 0);
            const std::string strJob = argStr(req, 1);  // 20261031 ZJH 作业号过滤（空 = 不论）
            kit::JsonValue arr;   // 20261020 ZJH 最近的结果（旧的在前）
            kit::parseJson(kit::hostResults(p->pApi, 100), &arr);  // 20261031 ZJH 向宿主取最近 100 条结果
            std::vector<std::string> vecAll;   // 20261020 ZJH 过滤后的
            for (std::size_t i = 0; i < arr.size(); ++i) {         // 20261031 ZJH 逐条过滤
                const kit::JsonValue& r = arr.at(i);               // 20261031 ZJH 第 i 条结果
                if (nState != 0 && op::resultStateCode(r["state"].toStr()) != nState) continue;   // 20261020 ZJH 按状态
                if (!strJob.empty() && strJob != std::to_string(r["jobId"].toInt(0))) continue;  // 20261020 ZJH 按作业
                vecAll.push_back(std::to_string(r["resultId"].toInt(0)));                        // 20261031 ZJH 留下结果号文字
            }
            std::vector<std::string> vecPage;   // 20261020 ZJH 这一页
            // 20261031 ZJH 从起始下标起取一页，上限 0 = 不限
            for (std::size_t i = static_cast<std::size_t>(nStart < 0 ? 0 : nStart); i < vecAll.size() && (nMax <= 0 || vecPage.size() < static_cast<std::size_t>(nMax)); ++i) vecPage.push_back(vecAll[i]);
            const bool bComplete = static_cast<std::size_t>(nStart < 0 ? 0 : nStart) + vecPage.size() >= vecAll.size();  // 20261031 ZJH 取完没有
            // 20261031 ZJH 回：取完没有、总数、这一页的结果号、Error 0
            respond(p, pCtx, UA_STATUSCODE_GOOD, {outBool(bComplete), outUInt(static_cast<UA_UInt32>(vecAll.size())), outStrings(vecPage), outError(0)});
            return;                     // 20261031 ZJH 已回答
        }
        case Target::GetResultById: {   // 20261020 ZJH [ResultId] → [ResultState, JobId, RecipeId, MeasId, PartId, CreationTime, ResultContent, Error]
            long long nId = 0;          // 20261031 ZJH 结果号
            // 20261031 ZJH 结果号不是合法号：回 Error 未执行
            if (!op::parseId(argStr(req, 0), &nId)) { respond(p, pCtx, UA_STATUSCODE_GOOD, failOutputs(p, ref, -kErrNotExecuted)); return; }
            kit::JsonValue rec;   // 20261020 ZJH 这一条
            if (!kit::parseJson(kit::hostResult(p->pApi, static_cast<unsigned>(nId)), &rec) || !rec.isObject()) { respond(p, pCtx, UA_STATUSCODE_BADNOTFOUND, {}); return; }   // 20261020 ZJH 宿主没留（同 MERLIC BadNotFound）
            std::vector<UA_Variant> v;   // 20261020 ZJH 出参
            UA_Variant vs;               // 20261031 ZJH ResultState 出参
            UA_Int32 nState = op::resultStateCode(rec["state"].toStr());  // 20261031 ZJH 结果状态名转 MERLIC 的号
            UA_Variant_setScalarCopy(&vs, &nState, &UA_TYPES[UA_TYPES_INT32]);  // 20261031 ZJH 拷进 Variant
            v.push_back(vs);             // 20261031 ZJH 第 1 个出参：ResultState
            v.push_back(outString(std::to_string(rec["jobId"].toInt(0))));      // 20261031 ZJH 第 2 个：JobId
            v.push_back(outString(std::to_string(rec["recipeNo"].toInt(0))));   // 20261031 ZJH 第 3 个：RecipeId
            v.push_back(outString(rec["measId"].toStr()));                      // 20261031 ZJH 第 4 个：MeasId
            v.push_back(outString(rec["partId"].toStr()));                      // 20261031 ZJH 第 5 个：PartId
            UA_Variant vt;  // 20261031 ZJH CreationTime 出参
            UA_DateTime t = op::uaTimeOfIso(rec["timestamp"].toStr());          // 20261031 ZJH 宿主的 ISO 时间串转 UA 时间
            UA_Variant_setScalarCopy(&vt, &t, &UA_TYPES[UA_TYPES_DATETIME]);    // 20261031 ZJH 拷进 Variant
            v.push_back(vt);  // 20261031 ZJH 第 6 个：CreationTime
            UA_Variant vc;    // 20261031 ZJH ResultContent 出参
            contentOf(p, op::resultValuesOf(rec), &vc);  // 20261031 ZJH 按设置拼结果内容
            v.push_back(vc);  // 20261031 ZJH 第 7 个：ResultContent
            v.push_back(outError(0));                    // 20261031 ZJH 第 8 个：Error 0
            respond(p, pCtx, UA_STATUSCODE_GOOD, std::move(v));  // 20261031 ZJH 回答，出参交给 respond
            return;           // 20261031 ZJH 已回答
        }
    }
}

// 20261020 ZJH 取出服务器排着的异步方法逐个做
void takeAsyncOps(OpcInst* p) {
    for (int i = 0; i < 64; ++i) {   // 20261020 ZJH 一轮最多 64 个（再多下一轮）
        UA_AsyncOperationType eType = UA_ASYNCOPERATIONTYPE_INVALID;   // 20261020 ZJH 类型
        const UA_AsyncOperationRequest* pReq = nullptr;                // 20261020 ZJH 请求
        void* pCtx = nullptr;                                          // 20261020 ZJH 上下文
        UA_DateTime tTimeout = 0;                                      // 20261020 ZJH 库给的截止（墙钟）
        if (!UA_Server_getAsyncOperationNonBlocking(p->pServer, &eType, &pReq, &pCtx, &tTimeout)) return;   // 20261020 ZJH 没有了
        if (eType != UA_ASYNCOPERATIONTYPE_CALL || !pReq) { respond(p, pCtx, UA_STATUSCODE_BADNOTSUPPORTED, {}); continue; }   // 20261020 ZJH 只有方法调用
        // 20261020 ZJH Q15g 评审 A-S1：库那一侧的截止换算成单调毫秒、提前 2 s——在途最晚到这里就回，不等库先超时把上下文释放（之后再回就是野指针）
        const long long nLibLeftMs = static_cast<long long>((tTimeout - UA_DateTime_now()) / UA_DATETIME_MSEC);
        const unsigned long long nHard = tickMs() + static_cast<unsigned long long>(nLibLeftMs > 2000 ? nLibLeftMs - 2000 : 0);  // 20261031 ZJH 硬截止：库的截止提前 2 秒，不够就是此刻
        try {  // 20261031 ZJH 一个调用出异常不能连累后面的
            dispatchCall(p, pReq->callMethodRequest, pCtx, nHard);  // 20261031 ZJH 按方法分派处理
        } catch (const std::exception& e) {   // 20261020 ZJH 一个调用出异常：回内部错误，接着下一个（抛点都在回答之前，不会回两次）
            logWarn(p, std::string("处理方法调用时出错：") + e.what());       // 20261031 ZJH 记一条警告
            respond(p, pCtx, UA_STATUSCODE_BADINTERNALERROR, {});   // 20261031 ZJH 回内部错误
        }
    }
}

// 20261020 ZJH 在途方法到点：等动作的回 Error = −0x2D20；等结果的回 Error = −0x2D21（照 MERLIC：状态 Good、看 Error；取舍 G-s）
void checkTimeouts(OpcInst* p) {
    const unsigned long long nNow = tickMs();   // 20261020 ZJH 此刻
    for (std::size_t i = 0; i < p->vecPending.size();) {                 // 20261031 ZJH 逐个在途，回掉的就地移除
        const Pending& pd = p->vecPending[i];   // 20261031 ZJH 第 i 个在途
        if (nNow < pd.nDeadline && nNow < pd.nHard) { ++i; continue; }   // 20261020 ZJH 没到
        const int nError = pd.bWaitResult ? -kErrWaitTimeout : -kErrNoAnswer;   // 20261020 ZJH 哪一种
        std::vector<UA_Variant> v = failOutputs(p, pd.ref, nError, pd.vecLayout.size());   // 20261020 ZJH 先造出参
        // 20261031 ZJH 从在途表摘下这一个
        const Pending done = takePending(p, i);
        respond(p, done.pCtx, UA_STATUSCODE_GOOD, std::move(v));                // 20261031 ZJH 回答：状态 Good，Error 带超时码
    }
}

// ===========================================================================
// 20261020 ZJH 地址空间的静态部分（起实例时建一次）
// ===========================================================================
void buildStatic(OpcInst* p) {
    UA_Server* pS = p->pServer;              // 20261020 ZJH 服务器
    const UA_UInt16 nMv = p->nNsMv, nVc = p->nNsVc;   // 20261020 ZJH 两个命名空间
    const UA_DataType* tStr = &UA_TYPES[UA_TYPES_STRING];  // 20261031 ZJH 字符串类型
    const UA_DataType* tInt = &UA_TYPES[UA_TYPES_INT32];   // 20261031 ZJH 32 位整数类型
    const UA_DataType* tUInt = &UA_TYPES[UA_TYPES_UINT32];  // 20261031 ZJH 无符号 32 位类型
    const UA_DataType* tBool = &UA_TYPES[UA_TYPES_BOOLEAN];  // 20261031 ZJH 布尔类型
    // 20261020 ZJH VisionSystem：事件通知源（客户端订阅它收全部事件，同 MERLIC）；BrowseName 在 ns=1（同 MERLIC 的 1:VisionSystem，Q15g 评审 B-I4）
    op::addObject(pS, kVs, "", 1, "VisionSystem", p->set.strSystemName, false, UA_NS0ID_OBJECTSFOLDER);
    UA_Server_writeEventNotifier(pS, op::sid(kVs), UA_EVENTNOTIFIER_SUBSCRIBE_TO_EVENT);  // 20261031 ZJH 允许订阅事件
    // 20261020 ZJH 视觉状态机
    op::addObject(pS, kVsm, kVs, nMv, "VisionStateMachine", "VisionStateMachine");
    op::addTextVar(pS, kVsm + ".CurrentState", kVsm, 0, "CurrentState", "");              // 20261031 ZJH 视觉状态机的当前状态
    op::addTextVar(pS, kVsm + ".LastTransition", kVsm, 0, "LastTransition", "");          // 20261031 ZJH 视觉状态机的上一次转换
    // 20261031 ZJH Halt 方法：只有 Error 出参
    addMethodReg(p, kVsm + ".Halt", kVsm, nMv, "Halt", {}, {argError()}, mref(Target::StateMethod, op::Method::Halt));
    // 20261031 ZJH Reset 方法
    addMethodReg(p, kVsm + ".Reset", kVsm, nMv, "Reset", {}, {argError()}, mref(Target::StateMethod, op::Method::Reset));
    // 20261031 ZJH SelectModeAutomatic 方法
    addMethodReg(p, kVsm + ".SelectModeAutomatic", kVsm, nMv, "SelectModeAutomatic", {}, {argError()}, mref(Target::StateMethod, op::Method::SelectModeAutomatic));
    // 20261020 ZJH 自动模式子状态机：开始 / 停止 / 中止
    op::addObject(pS, kAsm, kVsm, nMv, "AutomaticModeStateMachine", "AutomaticModeStateMachine");
    op::addTextVar(pS, kAsm + ".CurrentState", kAsm, 0, "CurrentState", "");  // 20261031 ZJH 自动模式的当前状态
    op::addTextVar(pS, kAsm + ".LastTransition", kAsm, 0, "LastTransition", "");  // 20261031 ZJH 自动模式的上一次转换
    // 20261031 ZJH 开始方法的入参：MeasId、PartId、RecipeId、ProductId、Parameters
    const std::vector<op::ArgSpec> vecStartIn = {{"MeasId", tStr, UA_VALUERANK_SCALAR, "optional"}, {"PartId", tStr, UA_VALUERANK_SCALAR, "optional"},
                                                 {"RecipeId", tStr, UA_VALUERANK_SCALAR, "optional: must be the prepared recipe"},
                                                 {"ProductId", tStr, UA_VALUERANK_SCALAR, "ignored"}, {"Parameters", nullptr, UA_VALUERANK_ANY, "must be empty (not supported)"}};
    // 20261031 ZJH StartSingleJob：出 JobId 与 Error
    addMethodReg(p, kAsm + ".StartSingleJob", kAsm, nMv, "StartSingleJob", vecStartIn, {argJobId(), argError()}, mref(Target::StateMethod, op::Method::StartSingleJob));
    // 20261031 ZJH StartContinuous：出 JobId 与 Error
    addMethodReg(p, kAsm + ".StartContinuous", kAsm, nMv, "StartContinuous", vecStartIn, {argJobId(), argError()}, mref(Target::StateMethod, op::Method::StartContinuous));
    // 20261031 ZJH 停止 / 中止的入参：原因码与原因说明
    const std::vector<op::ArgSpec> vecStopIn = {{"Cause", tInt, UA_VALUERANK_SCALAR, "non-zero is logged"}, {"CauseDescription", tStr, UA_VALUERANK_SCALAR, ""}};
    // 20261031 ZJH Stop 方法
    addMethodReg(p, kAsm + ".Stop", kAsm, nMv, "Stop", vecStopIn, {argError()}, mref(Target::StateMethod, op::Method::Stop));
    // 20261031 ZJH Abort 方法
    addMethodReg(p, kAsm + ".Abort", kAsm, nMv, "Abort", vecStopIn, {argError()}, mref(Target::StateMethod, op::Method::Abort));
    // 20261020 ZJH 前端接管子状态机（界面接管时活动）
    op::addObject(pS, kFsm, kVsm, nVc, "FrontendAccessModeStateMachine", "FrontendAccessModeStateMachine");
    op::addTextVar(pS, kFsm + ".CurrentState", kFsm, 0, "CurrentState", "");  // 20261031 ZJH 前端接管状态机的当前状态
    // 20261020 ZJH 通知层级（取舍 G-u）：VisionSystem → 视觉状态机 → 自动模式状态机 一路 HasEventSource——给按通知层级浏览的客户端（UaExpert 的事件视图）看；
    // 投递不靠它（库本来就顺 HasComponent 往上交，变异 O44 删掉照样收到）
    auto eid = [](const std::string& s) {   // 20261020 ZJH ns=1 字符串号的 ExpandedNodeId（视图：库拷贝）
        UA_ExpandedNodeId e;                // 20261031 ZJH 引用目标
        UA_ExpandedNodeId_init(&e);         // 20261031 ZJH 清成缺省
        e.nodeId = op::sid(s);              // 20261031 ZJH 指向 ns=1 的字符串号
        return e;  // 20261031 ZJH 交回
    };
    // 20261031 ZJH VisionSystem 到视觉状态机的 HasEventSource
    UA_Server_addReference(pS, op::sid(kVs), UA_NODEID_NUMERIC(0, UA_NS0ID_HASEVENTSOURCE), eid(kVsm), true);
    // 20261031 ZJH 视觉状态机到自动模式状态机的 HasEventSource
    UA_Server_addReference(pS, op::sid(kVsm), UA_NODEID_NUMERIC(0, UA_NS0ID_HASEVENTSOURCE), eid(kAsm), true);
    // 20261020 ZJH 配方管理
    op::addObject(pS, kRm, kVs, nMv, "RecipeManagement", "RecipeManagement");
    addMethodReg(p, kRm + ".GetRecipeListFiltered", kRm, nMv, "GetRecipeListFiltered",  // 20261031 ZJH GetRecipeListFiltered：按号、准备状态分页查配方
                 {{"ExternalId", tStr, UA_VALUERANK_SCALAR, "empty = any"}, {"IsPrepared", tInt, UA_VALUERANK_SCALAR, "0 = not prepared, 1 = prepared, 2 = any"},
                  {"MaxResults", tUInt, UA_VALUERANK_SCALAR, "0 = no limit"}, {"StartIndex", tUInt, UA_VALUERANK_SCALAR, ""}},
                 {{"IsComplete", tBool, UA_VALUERANK_SCALAR, ""}, {"ResultCount", tUInt, UA_VALUERANK_SCALAR, ""}, {"RecipeIds", tStr, 1, ""}, argError()}, mref(Target::GetRecipes));
    // 20261031 ZJH PrepareRecipe：入外部号与内部号，出内部号、完成与否、Error
    addMethodReg(p, kRm + ".PrepareRecipe", kRm, nMv, "PrepareRecipe", {{"ExternalId", tStr, UA_VALUERANK_SCALAR, ""}, {"InternalIdIn", tStr, UA_VALUERANK_SCALAR, ""}},
                 {{"InternalIdOut", tStr, UA_VALUERANK_SCALAR, ""}, {"IsCompleted", tBool, UA_VALUERANK_SCALAR, ""}, argError()}, mref(Target::StateMethod, op::Method::PrepareRecipe));
    // 20261031 ZJH UnprepareRecipe：入外部号与内部号，出内部号与 Error
    addMethodReg(p, kRm + ".UnprepareRecipe", kRm, nMv, "UnprepareRecipe", {{"ExternalId", tStr, UA_VALUERANK_SCALAR, ""}, {"InternalIdIn", tStr, UA_VALUERANK_SCALAR, ""}},
                 {{"InternalIdOut", tStr, UA_VALUERANK_SCALAR, ""}, argError()}, mref(Target::StateMethod, op::Method::UnprepareRecipe));
    // 20261031 ZJH 开了显示配方就建 Recipes 文件夹
    if (p->set.bShowRecipes) op::addObject(pS, kRecipes, kRm, nMv, "Recipes", "Recipes", true);
    // 20261020 ZJH 结果管理
    op::addObject(pS, kResM, kVs, nMv, "ResultManagement", "ResultManagement");
    addMethodReg(p, kResM + ".GetResultById", kResM, nMv, "GetResultById", {{"ResultId", tStr, UA_VALUERANK_SCALAR, ""}},  // 20261031 ZJH GetResultById：按结果号取一条结果
                 {{"ResultState", tInt, UA_VALUERANK_SCALAR, ""}, {"JobId", tStr, UA_VALUERANK_SCALAR, ""}, {"RecipeId", tStr, UA_VALUERANK_SCALAR, ""},
                  {"MeasId", tStr, UA_VALUERANK_SCALAR, ""}, {"PartId", tStr, UA_VALUERANK_SCALAR, ""}, {"CreationTime", &UA_TYPES[UA_TYPES_DATETIME], UA_VALUERANK_SCALAR, ""},
                  {"ResultContent", nullptr, UA_VALUERANK_ANY, ""}, argError()}, mref(Target::GetResultById));
    addMethodReg(p, kResM + ".GetResultListFiltered", kResM, nMv, "GetResultListFiltered",  // 20261031 ZJH GetResultListFiltered：按状态、作业号分页查结果
                 {{"ResultState", tInt, UA_VALUERANK_SCALAR, "0 = any"}, {"JobId", tStr, UA_VALUERANK_SCALAR, "empty = any"},
                  {"MaxResults", tUInt, UA_VALUERANK_SCALAR, "0 = no limit"}, {"StartIndex", tUInt, UA_VALUERANK_SCALAR, ""}},
                 {{"IsComplete", tBool, UA_VALUERANK_SCALAR, ""}, {"ResultCount", tUInt, UA_VALUERANK_SCALAR, ""}, {"ResultIds", tStr, 1, ""}, argError()}, mref(Target::GetResults));
    // 20261031 ZJH 条数大于 0 才建 Results 文件夹
    if (p->set.nResultsCount > 0) op::addObject(pS, kResults, kResM, nMv, "Results", "Results", true);
    // 20261020 ZJH VisionCompanion：SystemInfo + JobExecutors
    if (p->set.bVisionCompanion) {  // 20261031 ZJH 开了 VisionCompanion 才建这一支
        op::addObject(pS, kVc, kVs, nVc, "VisionCompanion", "VisionCompanion");  // 20261031 ZJH VisionCompanion 对象
        op::addObject(pS, kSi, kVc, nVc, "SystemInfo", "SystemInfo");            // 20261031 ZJH SystemInfo 对象
        op::addStringVar(pS, kSi + ".CurrentState", kSi, nVc, "CurrentState", "");  // 20261031 ZJH 当前状态
        op::addStringVar(pS, kSi + ".CurrentState.Name", kSi + ".CurrentState", nVc, "Name", "");  // 20261031 ZJH 当前状态名
        UA_Int32 nZero = 0;   // 20261020 ZJH 初值
        UA_Variant vz;        // 20261031 ZJH Id 的初值 Variant
        UA_Variant_setScalar(&vz, &nZero, tInt);  // 20261031 ZJH 只引用，建节点时服务器深拷
        op::addVariable(pS, kSi + ".CurrentState.Id", kSi + ".CurrentState", nVc, "Id", "Id", tInt, vz);  // 20261031 ZJH 当前状态号
        op::addStringVar(pS, kSi + ".LatestJobId", kSi, nVc, "LatestJobId", "");  // 20261031 ZJH 最近作业号
        op::addStringVar(pS, kSi + ".LatestResultId", kSi, nVc, "LatestResultId", "");                    // 20261031 ZJH 最近结果号
        UA_Variant vArr;   // 20261020 ZJH 空字符串数组
        UA_Variant_setArray(&vArr, UA_EMPTY_ARRAY_SENTINEL, 0, tStr);             // 20261031 ZJH 空数组也是数组（不是 null）
        // 20261031 ZJH PreparedRecipeIds：一维字符串数组
        const UA_StatusCode rcIds = op::addVariable(pS, kSi + ".PreparedRecipeIds", kSi, nVc, "PreparedRecipeIds", "PreparedRecipeIds", tStr, vArr, 1);
        if (rcIds != UA_STATUSCODE_GOOD) logWarn(p, std::string("建节点 PreparedRecipeIds 不成：") + UA_StatusCode_name(rcIds));   // 20261020 ZJH 建不了记一笔（数组节点的类型检查最容易出问题）
        op::addObject(pS, kJes, kVc, nVc, "JobExecutors", "JobExecutors", true);  // 20261031 ZJH JobExecutors 文件夹（按配方动态建执行器）
    }
    // 20261020 ZJH 事件类型（R6）
    // 20261031 ZJH 状态变了：从哪到哪
    p->evtType[EvStateChanged] = addEventType(p, "StateChangedEventType", {{"FromState", &UA_TYPES[UA_TYPES_LOCALIZEDTEXT]}, {"ToState", &UA_TYPES[UA_TYPES_LOCALIZEDTEXT]}});
    // 20261031 ZJH 作业开始：作业号、配方号、MeasId、PartId
    p->evtType[EvJobStarted] = addEventType(p, "JobStartedEventType", {{"JobId", tStr}, {"RecipeId", tStr}, {"MeasId", tStr}, {"PartId", tStr}});
    p->evtType[EvReady] = addEventType(p, "ReadyEventType", {{"JobId", tStr}});  // 20261031 ZJH 进就绪：刚结束的作业号
    p->evtType[EvRecipePrepared] = addEventType(p, "RecipePreparedEventType", {{"RecipeId", tStr}});  // 20261031 ZJH 配方已准备
    p->evtType[EvRecipeUnprepared] = addEventType(p, "RecipeUnpreparedEventType", {{"RecipeId", tStr}});  // 20261031 ZJH 配方已撤
    // 20261031 ZJH 结果出来了：号、状态、时间、耗时、内容
    p->evtType[EvResultReady] = addEventType(p, "ResultReadyEventType", {{"ResultId", tStr}, {"JobId", tStr}, {"RecipeId", tStr}, {"ResultState", tInt}, {"MeasId", tStr},
                                                                         {"PartId", tStr}, {"StartTime", &UA_TYPES[UA_TYPES_DATETIME]}, {"EndTime", &UA_TYPES[UA_TYPES_DATETIME]},
                                                                         {"AcquisitionDuration", &UA_TYPES[UA_TYPES_DOUBLE]}, {"ProcessingDuration", &UA_TYPES[UA_TYPES_DOUBLE]},
                                                                         {"ResultContent", &UA_TYPES[UA_TYPES_VARIANT], UA_VALUERANK_ANY}});
    // 20261031 ZJH Quartz 的错误：码、一句话、全文、来源
    p->evtType[EvError] = addEventType(p, "QuartzErrorEventType", {{"Code", tUInt}, {"Brief", tStr}, {"Message", tStr}, {"Cause", tStr}});
}

// ===========================================================================
// 20261020 ZJH 插件线程
// ===========================================================================
void runLoop(OpcInst* p) {
    // 20261031 ZJH 记服务器起来的日志，带端点地址
    logInfo(p, "OPC UA 服务器起来了：opc.tcp://" + (p->set.strBind == "0.0.0.0" ? std::string("<全部网卡>") : p->set.strBind) + ":" + std::to_string(p->set.nPort));
    for (;;) {   // 20261020 ZJH 直到要停或 Shutdown
        if (p->bStop.load()) break;   // 20261020 ZJH 宿主调了 stop
        bool bGoOn = true;            // 20261020 ZJH 没收到 Shutdown
        for (int i = 0; i < kMaxEventsPerRound && bGoOn; ++i) {   // 20261020 ZJH 宿主事件：第一个最多等 5 ms，之后有就取、没有就走
            int nType = QUARTZ_COMM_EVENT_NONE;                   // 20261031 ZJH 事件类型
            // 20261031 ZJH 取一个宿主事件，第一个等一会儿，之后不等
            const char* szJson = p->pApi->waitEvent(p->pApi->pCtx, i == 0 ? kEventWaitMs : 0, &nType);
            if (!szJson) break;   // 20261020 ZJH 没有了
            try {   // 20261020 ZJH 一个事件出异常记日志、接着处理下一个
                bGoOn = handleHostEvent(p, nType, szJson);  // 20261031 ZJH 处理事件，Shutdown 时返回假
            } catch (const std::exception& e) {             // 20261031 ZJH 标准异常
                logWarn(p, std::string("处理事件时出错：") + e.what());  // 20261031 ZJH 记警告，接着处理下一个
            }
        }
        if (!bGoOn) break;   // 20261020 ZJH Shutdown：收尾
        UA_Server_run_iterate(p->pServer, false);   // 20261020 ZJH 服务器跑一轮（不等网络：等在宿主事件上；异步结果也在这里按 5 ms 周期发出去）
        takeAsyncOps(p);                            // 20261020 ZJH 新来的方法调用
        checkTimeouts(p);                           // 20261020 ZJH 到点的在途
    }
    // 20261020 ZJH 在途的尽力回「停了」（Q15g 评审 A-M8：随后 run_shutdown 先关通道，客户端多半收不到，等它自己的请求超时）
    for (const Pending& pd : p->vecPending) respond(p, pd.pCtx, UA_STATUSCODE_BADSHUTDOWN, {});
    p->vecPending.clear();      // 20261031 ZJH 在途全部回过，清空
}

void runGuarded(OpcInst* p) {   // 20261020 ZJH 线程入口：接住一切异常（不许逃出线程函数）
    try {                       // 20261031 ZJH 接住主循环抛出的一切
        runLoop(p);             // 20261031 ZJH 跑主循环
    } catch (...) {             // 20261031 ZJH 任何异常
        // 20261020 ZJH Q15g 评审 A-M9：线程没了就没人跑服务器——关掉端口（客户端连上不会挂住），记错误；之后宿主 stop 时只删服务器
        logError(p, "插件线程异常退出：OPC UA 端口已关，请重启实例");
        if (p->bStarted) {  // 20261031 ZJH 端口开着才关
            UA_Server_run_shutdown(p->pServer);  // 20261031 ZJH 关端口与连接
            p->bStarted = false;                 // 20261031 ZJH 记为已关
        }
    }
}

// 20261020 ZJH 拆服务器（线程已停）：关端口、删树、放事件类型号
void destroyServer(OpcInst* p) {
    if (!p->pServer) return;   // 20261020 ZJH 没起
    if (p->bStarted) UA_Server_run_shutdown(p->pServer);   // 20261020 ZJH 关监听与连接（没起来不关：库会报一条误导的错误，Q15g 评审 A-M7）
    p->bStarted = false;                  // 20261031 ZJH 记为没起
    UA_Server_delete(p->pServer);         // 20261020 ZJH 删（连同配置）
    p->pServer = nullptr;                 // 20261031 ZJH 指针作废
    for (UA_NodeId& id : p->evtType) UA_NodeId_clear(&id);   // 20261020 ZJH 拷出来的号
    p->mapMethods.clear();                // 20261031 ZJH 方法登记表清空
    p->mapBuilt.clear();                  // 20261031 ZJH 已建的动态节点表清空
    p->mapJeLayout.clear();               // 20261031 ZJH 各执行器的结果区清单清空
    p->mapQueues.clear();                 // 20261031 ZJH 各执行器的 Deque 队列清空
    p->dqRecent.clear();                  // 20261031 ZJH 最近结果清空
    p->vecPending.clear();                // 20261031 ZJH 在途清空
    p->nPrepared = -1;                    // 20261031 ZJH 没有准备着的配方
}

// ===========================================================================
// 20261020 ZJH 函数表（入口一律接住异常）
// ===========================================================================
const char* pluginName() { return kName; }         // 20261020 ZJH 插件名
const char* pluginVersion() { return kVersion; }   // 20261020 ZJH 插件版本
// 20261031 ZJH 一句话说明
const char* pluginDescription() { return "OPC UA：内嵌 OPC UA 服务器（open62541），节点与方法照 MERLIC OPC UA 插件（Machine Vision 状态机、配方、结果、VisionCompanion）"; }
unsigned int pluginCapabilities() { return QUARTZ_COMM_ACCESS_MONITOR | QUARTZ_COMM_ACCESS_CONTROL; }   // 20261020 ZJH 监视 + 控制
const char* pluginParamSpecs() { return op::paramSpecsJson(); }  // 20261031 ZJH 参数声明

// 20261031 ZJH 校验一份配置，结果按查询类约定写进 pOut
int pluginValidate(const char* szConfig, char* pOut, int nOutBytes) {
    try {  // 20261031 ZJH 接住异常，不让它跨出 DLL
        kit::InstanceConfig cfg;   // 20261020 ZJH 配置
        std::string strErr;        // 20261031 ZJH 解析失败的原因
        if (!kit::parseInstanceConfig(szConfig, &cfg, &strErr)) {   // 20261020 ZJH 读不出（不该有）
            // 20261031 ZJH 拼一条 error 消息
            const std::string s = R"({"messages":[{"level":"error","text":)" + kit::jsonQuote("配置读不出：" + strErr) + "}]}";
            return quartzCommPutStr(pOut, nOutBytes, s.c_str());                   // 20261031 ZJH 写回，返回需要的字节数
        }
        return quartzCommPutStr(pOut, nOutBytes, op::validateJson(cfg).c_str());   // 20261020 ZJH 纯逻辑校验
    } catch (...) {  // 20261031 ZJH 内部异常
        // 20261031 ZJH 写一条 error 消息
        return quartzCommPutStr(pOut, nOutBytes, R"({"messages":[{"level":"error","text":"校验时插件内部出错"}]})");
    }
}

void* pluginCreate() { return new (std::nothrow) OpcInst(); }      // 20261020 ZJH 建实例
void pluginDestroy(void* h) { delete static_cast<OpcInst*>(h); }   // 20261020 ZJH 删实例（宿主保证先 stop）

// 20261020 ZJH 起实例：建服务器与地址空间、对齐宿主状态、开端口（开不了就起不来），再起线程
int startImpl(OpcInst* p, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    if (p->thr.joinable()) p->thr.join();   // 20261020 ZJH 线程自己退了、宿主没调 stop 又起：先收掉
    destroyServer(p);                        // 20261020 ZJH 同上：上一次的服务器
    std::string strErr;                      // 20261031 ZJH 配置读不出的原因
    // 20261031 ZJH 配置读不出：写回原因，起不来
    if (!kit::parseInstanceConfig(szConfig, &p->cfg, &strErr)) { quartzCommCopyStr(pErr, nErrBytes, ("配置读不出：" + strErr).c_str()); return 1; }
    p->set = op::settingsOf(p->cfg);         // 20261031 ZJH 读设置
    // 20261031 ZJH 监听地址不是 IPv4：起不来
    if (!op::isIpv4(p->set.strBind)) { quartzCommCopyStr(pErr, nErrBytes, ("监听地址要写 IPv4：" + p->set.strBind).c_str()); return 2; }
    // 20261031 ZJH 端口小于 1024：起不来
    if (p->cfg.paramInt("port", 48010) < 1024) { quartzCommCopyStr(pErr, nErrBytes, "端口不能小于 1024"); return 2; }
    p->pApi = pApi;   // 20261020 ZJH 宿主表（日志要用）
    // 20261020 ZJH 服务器配置：先放自己的日志插件再 setMinimal（事件循环会抓住这个指针，事后替换会悬空）
    p->logger.log = uaLog;       // 20261031 ZJH 库的日志转进实例日志
    p->logger.context = p;       // 20261031 ZJH 回调上下文是本实例
    p->logger.clear = nullptr;   // 20261020 ZJH 归实例所有，不让库释放
    UA_ServerConfig cfg;         // 20261031 ZJH 服务器配置
    std::memset(&cfg, 0, sizeof(cfg));  // 20261031 ZJH 先全清零，setMinimal 再填
    cfg.logging = &p->logger;           // 20261031 ZJH 用自己的日志插件
    // 20261031 ZJH 按端口配最小服务器，不成就起不来
    if (UA_ServerConfig_setMinimal(&cfg, static_cast<UA_UInt16>(p->set.nPort), nullptr) != UA_STATUSCODE_GOOD) {
        UA_ServerConfig_clean(&cfg);    // 20261031 ZJH 释放已分配的配置
        quartzCommCopyStr(pErr, nErrBytes, "OPC UA 服务器配置不成");  // 20261031 ZJH 写回原因
        p->pApi = nullptr;              // 20261031 ZJH 不留宿主表
        return 3;                       // 20261031 ZJH 起不来：配置
    }
    // 20261020 ZJH 监听地址：0.0.0.0 = 全部网卡（主机名空）；否则只听这个地址
    const std::string strUrl = "opc.tcp://" + (p->set.strBind == "0.0.0.0" ? std::string() : p->set.strBind) + ":" + std::to_string(p->set.nPort);
    UA_Array_delete(cfg.serverUrls, cfg.serverUrlsSize, &UA_TYPES[UA_TYPES_STRING]);  // 20261031 ZJH 删掉 setMinimal 配的地址表
    cfg.serverUrls = static_cast<UA_String*>(UA_Array_new(1, &UA_TYPES[UA_TYPES_STRING]));  // 20261031 ZJH 新建一项的地址表
    cfg.serverUrlsSize = cfg.serverUrls ? 1 : 0;  // 20261031 ZJH 分配失败就是 0 项
    if (cfg.serverUrls) cfg.serverUrls[0] = UA_STRING_ALLOC(strUrl.c_str());                // 20261031 ZJH 写入监听地址
    // 20261020 ZJH 应用描述：ns=1 的 URI 由它定
    UA_String_clear(&cfg.applicationDescription.applicationUri);
    cfg.applicationDescription.applicationUri = UA_STRING_ALLOC(("urn:quartz:opcua:" + std::to_string(p->cfg.nId)).c_str());  // 20261031 ZJH ns=1 的 URI 带实例编号，多实例不撞
    UA_LocalizedText_clear(&cfg.applicationDescription.applicationName);        // 20261031 ZJH 清掉缺省的应用名
    cfg.applicationDescription.applicationName = UA_LOCALIZEDTEXT_ALLOC("", "Quartz OPC UA");  // 20261031 ZJH 应用名
    // 20261020 ZJH 访问控制：只许匿名（取舍 G-b；不配的话库报「未配置访问控制」并放开一切），节点管理一律拒（取舍 G-o）
    if (cfg.accessControl.clear) cfg.accessControl.clear(&cfg.accessControl);   // 20261020 ZJH 先拆掉 setMinimal 配的那份
    UA_AccessControl_default(&cfg, true, nullptr, 0, nullptr);                  // 20261031 ZJH 只许匿名（不配用户名密码）
    cfg.accessControl.allowAddNode = denyAddNode;  // 20261031 ZJH 拒绝客户端加节点
    cfg.accessControl.allowAddReference = denyAddReference;                     // 20261031 ZJH 拒绝客户端加引用
    cfg.accessControl.allowDeleteNode = denyDeleteNode;  // 20261031 ZJH 拒绝客户端删节点
    cfg.accessControl.allowDeleteReference = denyDeleteReference;               // 20261031 ZJH 拒绝客户端删引用
    cfg.asyncOperationTimeout = kAsyncTimeoutMs;   // 20261020 ZJH 库这一侧 1 h：插件自己是超时裁判（取舍 G-l）
    cfg.maxAsyncOperationQueueSize = 256;          // 20261020 ZJH 排着的调用上限
    cfg.tcpReuseAddr = false;                      // 20261020 ZJH 端口被占用就起不来（不抢别人的端口）
    p->pServer = UA_Server_newWithConfig(&cfg);    // 20261020 ZJH 建服务器（配置交给它）
    // 20261031 ZJH 建不了：写回原因，起不来
    if (!p->pServer) { quartzCommCopyStr(pErr, nErrBytes, "OPC UA 服务器建不了"); p->pApi = nullptr; return 3; }
    // 20261020 ZJH Q15g 评审 A-S2（取舍 G-e）：1.4 的库只在每 1 s 一次的「查异步超时」周期回调里把异步方法的结果发给客户端——
    // 每个方法调用平均晚 0.5 s。这个回调是服务器建好时的第一个定时器（号 1，见库 ua_server_async.c 的 UA_AsyncManager_init），用公开接口把周期改成 5 ms
#if UA_OPEN62541_VER_MAJOR == 1 && UA_OPEN62541_VER_MINOR == 4
    const UA_StatusCode rcTimer = UA_Server_changeRepeatedCallbackInterval(p->pServer, 1, kAsyncDeliverMs);  // 20261031 ZJH 把 1 号定时器周期改成 5 毫秒
    // 20261031 ZJH 改不成记一条警告
    if (rcTimer != UA_STATUSCODE_GOOD) logWarn(p, std::string("改不了异步结果的发送周期（方法回答会晚到 1 s）：") + UA_StatusCode_name(rcTimer));
#else  // 20261031 ZJH 别的 open62541 版本
#error "open62541 不是 1.4：异步结果的发送周期要按新版本重核（取舍 G-e）"             // 20261031 ZJH 编译即报错，逼着按新版本重核
#endif
    p->nNsMv = UA_Server_addNamespace(p->pServer, kNsMvUri);   // 20261020 ZJH ns=2
    p->nNsVc = UA_Server_addNamespace(p->pServer, kNsVcUri);   // 20261020 ZJH ns=3
    p->mapMethods.clear();  // 20261031 ZJH 方法登记表从空起
    p->vecPending.clear();  // 20261031 ZJH 在途从空起
    p->ring = op::ResultRing(static_cast<std::size_t>(p->set.nResultsCount));  // 20261031 ZJH Results 文件夹的环形按条数重建
    buildStatic(p);   // 20261020 ZJH 静态的树
    // 20261020 ZJH 对齐宿主此刻的状态（新起的实例宿主不补发，CommAbi.h 的约定）
    p->snap = Snap();  // 20261031 ZJH 状态快照从空起
    p->strLatestJob.clear();  // 20261031 ZJH 最近作业号从空起
    p->strLatestResult.clear();  // 20261031 ZJH 最近结果号从空起
    refreshStatus(p);            // 20261031 ZJH 取宿主状态
    readRecipes(p);              // 20261031 ZJH 取配方表
    readLayout(p);               // 20261031 ZJH 取结果区清单
    syncRecipes(p);              // 20261031 ZJH 按配方表建 / 删配方节点
    writePrepared(p, false);     // 20261031 ZJH 写准备着的配方号
    writeState(p, nullptr);          // 20261031 ZJH 写各状态机的值
    if (p->set.bVisionCompanion) {   // 20261020 ZJH 最近号
        op::writeString(p->pServer, kSi + ".LatestJobId", p->strLatestJob);  // 20261031 ZJH 最近作业号
        op::writeString(p->pServer, kSi + ".LatestResultId", p->strLatestResult);  // 20261031 ZJH 最近结果号
    }
    // 20261020 ZJH 开端口（被占用 / 地址不可用：起不来）
    if (UA_Server_run_startup(p->pServer) != UA_STATUSCODE_GOOD) {                 // 20261031 ZJH 开端口
        destroyServer(p);  // 20261031 ZJH 开不了：拆掉服务器
        // 20261031 ZJH 写回原因
        quartzCommCopyStr(pErr, nErrBytes, ("开不了 " + strUrl + "（端口被占用或地址不是本机的）").c_str());
        p->pApi = nullptr;  // 20261031 ZJH 不留宿主表
        return 5;           // 20261031 ZJH 起不来：端口
    }
    p->bStarted = true;   // 20261020 ZJH 起来了（拆时要 run_shutdown）
    p->bStop = false;                      // 20261031 ZJH 清停止标志
    p->thr = std::thread(runGuarded, p);   // 20261020 ZJH 起不了会抛 std::system_error（外面一层接）
    return 0;             // 20261031 ZJH 起成了
}

// 20261031 ZJH 起实例的入口：接住异常并回滚
int pluginStart(void* h, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    auto* p = static_cast<OpcInst*>(h);   // 20261020 ZJH 实例
    try {  // 20261031 ZJH 接住异常，不让它跨出 DLL
        return startImpl(p, szConfig, pApi, pErr, nErrBytes);  // 20261031 ZJH 真正的起实例
    } catch (const std::exception& e) {                        // 20261031 ZJH 标准异常
        // 20261031 ZJH 写回原因
        quartzCommCopyStr(pErr, nErrBytes, (std::string("起不来：") + e.what()).c_str());
    } catch (...) {  // 20261031 ZJH 别的异常
        quartzCommCopyStr(pErr, nErrBytes, "起不来：插件内部出错");  // 20261031 ZJH 写回原因
    }
    destroyServer(p);  // 20261031 ZJH 回滚：拆服务器
    p->pApi = nullptr;  // 20261031 ZJH 不留宿主表
    return 4;           // 20261031 ZJH 起不来：内部异常
}

// 20261031 ZJH 停实例：叫停线程、等它退出，再拆服务器
void pluginStop(void* h) {
    auto* p = static_cast<OpcInst*>(h);   // 20261020 ZJH 实例
    p->bStop = true;   // 20261020 ZJH 叫停
    if (p->thr.joinable()) p->thr.join();   // 20261020 ZJH 最多等一轮（≤ 5 ms + 一次 iterate）
    destroyServer(p);   // 20261020 ZJH 关端口、删树（日志还能用：宿主表在 stop 返回前有效）
    p->pApi = nullptr;  // 20261020 ZJH stop 返回后宿主表失效
}

const QuartzCommVTable g_vt = {   // 20261020 ZJH 函数表
    // 20261031 ZJH 大小、名字、版本、说明、能力、参数声明、校验
    sizeof(QuartzCommVTable), pluginName, pluginVersion, pluginDescription, pluginCapabilities, pluginParamSpecs, pluginValidate,
    pluginCreate, pluginDestroy, pluginStart, pluginStop,
};

}   // namespace

extern "C" {  // 20261031 ZJH 导出符号按 C 链接

QUARTZ_COMM_EXPORT unsigned int quartzCommAbiVersion(void) { return QUARTZ_COMM_ABI_VERSION; }   // 20261020 ZJH 通讯 ABI 版本
QUARTZ_COMM_EXPORT const QuartzCommVTable* quartzCommVTable(void) { return &g_vt; }               // 20261020 ZJH 函数表

}   // extern "C"
