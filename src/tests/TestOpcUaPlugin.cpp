// 20261020 ZJH Q15g-P2…P4 OPC UA 插件的端到端用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15g-opcua-design.md R2–R7，取舍 G-a…G-u）：
// 真宿主 + 假产线 + 方案库夹具 + plugins/comm 的真 DLL；用例当 OPC UA 客户端（open62541 的 UA_Client，同一个 DLL）。
// 客户端调用放到工作线程里：方法要等宿主在界面线程上执行动作，主线程必须一直泵 Qt 事件（同步调用堵在主线程就死锁）
#include <doctest/doctest.h>
#include "CommPluginHost.h"   // 宿主
#include "RecipeManager.h"    // 20261020 ZJH 方案库夹具（准备着 1 号）
#include "Solution.h"         // 20261020 ZJH 空方案

#include <open62541/client.h>
#include <open62541/client_config_default.h>
#include <open62541/client_highlevel.h>
#include <open62541/client_subscriptions.h>
#include <open62541/plugin/log.h>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTcpServer>
#include <QTemporaryDir>

#include <atomic>
#include <chrono>
#include <cstring>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace quartz::app;   // 20261020 ZJH 宿主在应用层
using quartz::vision::LineCaller;
using quartz::vision::LineCommand;
using quartz::vision::LineResult;
using quartz::vision::LineRuntime;
using quartz::vision::LineSource;
using quartz::vision::LineState;
using quartz::vision::LineSteps;

namespace {   // 20261020 ZJH 本文件私有

bool pumpUntil(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (!fn()) {
        if (t.elapsed() > nMaxMs) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return true;
}

// 20261020 ZJH 只泵一会儿 Qt 事件
void pumpFor(int nMs) { pumpUntil([] { return false; }, nMs); }

// 20261020 ZJH 在工作线程里跑 fn，主线程泵 Qt 事件直到它跑完（最多 30 s）
template <class F>
auto inWorker(F fn) -> decltype(fn()) {
    auto fut = std::async(std::launch::async, fn);   // 20261020 ZJH 工作线程
    REQUIRE(pumpUntil([&fut] { return fut.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready; }, 30000));
    return fut.get();
}

// 20261020 ZJH 工作线程里等一个条件（不碰 Qt：只睡眠轮询；主线程在泵事件）
bool waitFor(const std::function<bool()>& fn, int nMaxMs) {
    for (int n = 0; n < nMaxMs; n += 20) {
        if (fn()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return fn();
}

// 20261020 ZJH 找一个现在没人用的端口
quint16 freePort() {
    QTcpServer s;
    REQUIRE(s.listen(QHostAddress::LocalHost, 0));
    const quint16 n = s.serverPort();
    s.close();
    return n;
}

// 20261020 ZJH 客户端不往控制台打日志
void quietLog(void*, UA_LogLevel, UA_LogCategory, const char*, va_list) {}
UA_Logger g_quiet{quietLog, nullptr, nullptr};

// 20261020 ZJH ns=1 字符串 NodeId（不拷贝：s 活到调用返回）
UA_NodeId sid(const std::string& s) {
    UA_NodeId id;
    id.namespaceIndex = 1;
    id.identifierType = UA_NODEIDTYPE_STRING;
    id.identifier.string.length = s.size();
    id.identifier.string.data = reinterpret_cast<UA_Byte*>(const_cast<char*>(s.data()));
    return id;
}

// 20261020 ZJH 一个 Variant 写成文字（String / LocalizedText 原样、整数十进制、布尔 true / false、NodeId 的串号或「i=号」）
std::string textOfVariant(const UA_Variant& v) {
    if (UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_STRING])) {
        const UA_String* t = static_cast<const UA_String*>(v.data);
        return std::string(reinterpret_cast<const char*>(t->data), t->length);
    }
    if (UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_LOCALIZEDTEXT])) {
        const UA_LocalizedText* t = static_cast<const UA_LocalizedText*>(v.data);
        return std::string(reinterpret_cast<const char*>(t->text.data), t->text.length);
    }
    if (UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_INT32])) return std::to_string(*static_cast<const UA_Int32*>(v.data));
    if (UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_UINT32])) return std::to_string(*static_cast<const UA_UInt32*>(v.data));
    if (UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_UINT16])) return std::to_string(*static_cast<const UA_UInt16*>(v.data));
    if (UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_BOOLEAN])) return *static_cast<const UA_Boolean*>(v.data) ? "true" : "false";
    if (UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_NODEID])) {
        const UA_NodeId* id = static_cast<const UA_NodeId*>(v.data);
        if (id->identifierType == UA_NODEIDTYPE_STRING) return std::string(reinterpret_cast<const char*>(id->identifier.string.data), id->identifier.string.length);
        if (id->identifierType == UA_NODEIDTYPE_NUMERIC) return "i=" + std::to_string(id->identifier.numeric);
    }
    return std::string();
}

// 20261020 ZJH 一个客户端（只在一条线程里用）
struct UaClient {
    UA_Client* p = nullptr;
    explicit UaClient(quint16 nPort) {
        UA_ClientConfig c;
        std::memset(&c, 0, sizeof(c));
        c.logging = &g_quiet;
        UA_ClientConfig_setDefault(&c);
        c.timeout = 15000;   // 20261020 ZJH 同步方法（Sync / 出队）可能等一会儿
        p = UA_Client_newWithConfig(&c);
        REQUIRE(p);
        const std::string strUrl = "opc.tcp://127.0.0.1:" + std::to_string(nPort);
        REQUIRE(UA_Client_connect(p, strUrl.c_str()) == UA_STATUSCODE_GOOD);
    }
    ~UaClient() {
        if (!p) return;
        UA_Client_disconnect(p);
        UA_Client_delete(p);
    }
    // 20261020 ZJH 读值（状态码 + 拷贝出来的 Variant）
    UA_StatusCode read(const std::string& strId, UA_Variant* pOut) { return UA_Client_readValueAttribute(p, sid(strId), pOut); }
    UA_StatusCode status(const std::string& strId) {   // 20261020 ZJH 只要状态码
        UA_Variant v;
        UA_Variant_init(&v);
        const UA_StatusCode sc = read(strId, &v);
        UA_Variant_clear(&v);
        return sc;
    }
    std::string text(const std::string& strId) {   // 20261020 ZJH LocalizedText 的文字
        UA_Variant v;
        UA_Variant_init(&v);
        std::string s;
        if (read(strId, &v) == UA_STATUSCODE_GOOD && UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_LOCALIZEDTEXT])) s = textOfVariant(v);
        UA_Variant_clear(&v);
        return s;
    }
    std::string str(const std::string& strId) {   // 20261020 ZJH String 值
        UA_Variant v;
        UA_Variant_init(&v);
        std::string s;
        if (read(strId, &v) == UA_STATUSCODE_GOOD && UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_STRING])) s = textOfVariant(v);
        UA_Variant_clear(&v);
        return s;
    }
    long long num(const std::string& strId) {   // 20261020 ZJH 整数值（Int32 / UInt32；读不到 = -999）
        UA_Variant v;
        UA_Variant_init(&v);
        long long n = -999;
        if (read(strId, &v) == UA_STATUSCODE_GOOD) {
            if (UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_INT32])) n = *static_cast<const UA_Int32*>(v.data);
            else if (UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_UINT32])) n = *static_cast<const UA_UInt32*>(v.data);
        }
        UA_Variant_clear(&v);
        return n;
    }
    bool flag(const std::string& strId) {   // 20261020 ZJH 布尔值
        UA_Variant v;
        UA_Variant_init(&v);
        bool b = false;
        if (read(strId, &v) == UA_STATUSCODE_GOOD && UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_BOOLEAN])) b = *static_cast<const UA_Boolean*>(v.data);
        UA_Variant_clear(&v);
        return b;
    }
    std::vector<std::string> strs(const std::string& strId) {   // 20261020 ZJH String 数组
        UA_Variant v;
        UA_Variant_init(&v);
        std::vector<std::string> vec;
        if (read(strId, &v) == UA_STATUSCODE_GOOD && v.type == &UA_TYPES[UA_TYPES_STRING] && !UA_Variant_isScalar(&v)) {
            for (std::size_t i = 0; i < v.arrayLength; ++i) {
                const UA_String& t = static_cast<const UA_String*>(v.data)[i];
                vec.emplace_back(reinterpret_cast<const char*>(t.data), t.length);
            }
        }
        UA_Variant_clear(&v);
        return vec;
    }
    std::string displayName(const std::string& strId) {   // 20261020 ZJH 显示名（节点不在 = 空）
        UA_LocalizedText t;
        UA_LocalizedText_init(&t);
        std::string s;
        if (UA_Client_readDisplayNameAttribute(p, sid(strId), &t) == UA_STATUSCODE_GOOD) s.assign(reinterpret_cast<const char*>(t.text.data), t.text.length);
        UA_LocalizedText_clear(&t);
        return s;
    }
    unsigned dataType(const std::string& strId) {   // 20261020 ZJH 变量的 DataType（ns=0 的号；读不到 = 0）
        UA_NodeId id;
        UA_NodeId_init(&id);
        unsigned n = 0;
        if (UA_Client_readDataTypeAttribute(p, sid(strId), &id) == UA_STATUSCODE_GOOD && id.identifierType == UA_NODEIDTYPE_NUMERIC) n = id.identifier.numeric;
        UA_NodeId_clear(&id);
        return n;
    }
    std::pair<int, std::string> browseName(const std::string& strId) {   // 20261020 ZJH BrowseName（命名空间号, 名字）
        UA_QualifiedName q;
        UA_QualifiedName_init(&q);
        std::pair<int, std::string> r{-1, std::string()};
        if (UA_Client_readBrowseNameAttribute(p, sid(strId), &q) == UA_STATUSCODE_GOOD) r = {q.namespaceIndex, std::string(reinterpret_cast<const char*>(q.name.data), q.name.length)};
        UA_QualifiedName_clear(&q);
        return r;
    }
};

// 20261020 ZJH 一次方法调用的结果
struct CallOut {
    UA_StatusCode            sc = UA_STATUSCODE_GOOD;   // 20261020 ZJH 方法状态码
    std::vector<std::string> vecStr;   // 20261020 ZJH 出参转成文字（String 原样、整数十进制、布尔 true / false、数组「[n]」、空 Variant 空串）
    long long                nError = -999999;   // 20261020 ZJH 最后一个出参（Error）
};
CallOut call(UaClient& c, const std::string& strObj, const std::string& strMethod, std::vector<UA_Variant> vecIn) {
    CallOut o;   // 20261020 ZJH 结果
    std::size_t nOut = 0;
    UA_Variant* pOut = nullptr;
    o.sc = UA_Client_call(c.p, sid(strObj), sid(strMethod), vecIn.size(), vecIn.empty() ? nullptr : vecIn.data(), &nOut, &pOut);
    for (UA_Variant& v : vecIn) UA_Variant_clear(&v);
    for (std::size_t i = 0; i < nOut; ++i) {   // 20261020 ZJH 出参逐个转文字
        const UA_Variant& v = pOut[i];
        std::string s;
        if (UA_Variant_isScalar(&v) || !v.type) {
            s = textOfVariant(v);
            if (i + 1 == nOut && UA_Variant_hasScalarType(&v, &UA_TYPES[UA_TYPES_INT32])) o.nError = *static_cast<const UA_Int32*>(v.data);
        } else {
            s = "[" + std::to_string(v.arrayLength) + "]";
            if (v.type == &UA_TYPES[UA_TYPES_STRING]) {   // 20261020 ZJH 字符串数组：逐个列出
                s += ":";
                for (std::size_t k = 0; k < v.arrayLength; ++k) {
                    const UA_String& t = static_cast<const UA_String*>(v.data)[k];
                    s += (k ? "," : "") + std::string(reinterpret_cast<const char*>(t.data), t.length);
                }
            }
        }
        o.vecStr.push_back(s);
    }
    UA_Array_delete(pOut, nOut, &UA_TYPES[UA_TYPES_VARIANT]);
    return o;
}
// 20261020 ZJH 入参的小工具
UA_Variant inStr(const std::string& s) { UA_Variant v; UA_String t; t.length = s.size(); t.data = reinterpret_cast<UA_Byte*>(const_cast<char*>(s.data())); UA_Variant_setScalarCopy(&v, &t, &UA_TYPES[UA_TYPES_STRING]); return v; }
UA_Variant inInt(UA_Int32 n) { UA_Variant v; UA_Variant_setScalarCopy(&v, &n, &UA_TYPES[UA_TYPES_INT32]); return v; }
UA_Variant inUInt(UA_UInt32 n) { UA_Variant v; UA_Variant_setScalarCopy(&v, &n, &UA_TYPES[UA_TYPES_UINT32]); return v; }
UA_Variant inEmpty() { UA_Variant v; UA_Variant_init(&v); return v; }
// 20261020 ZJH 标准开始方法的五个入参：MeasId、PartId、RecipeId、ProductId、Parameters
std::vector<UA_Variant> startArgs(const std::string& strMeas = "", const std::string& strRecipe = "") {
    return {inStr(strMeas), inStr(""), inStr(strRecipe), inStr(""), inEmpty()};
}

// 20261020 ZJH 事件收集器：一条线程开客户端订阅 VisionSystem 的事件，选 EventType、SourceName 与给定的 ns=2 字段，逐条记成文字
struct EventRow {
    std::string              strType;     // 20261020 ZJH 事件类型的号（ns=1 串号，如 1.EventTypes.StateChangedEventType）
    std::string              strSource;   // 20261020 ZJH SourceName
    std::string              strSourceNode;   // 20261020 ZJH SourceNode（ns=1 串号）
    std::vector<std::string> vecFields;   // 20261020 ZJH 给定字段（这个类型没有的 = 空）
};
class EventSink {
public:
    EventSink(quint16 nPort, std::vector<std::string> vecFields) : m_vecFields(std::move(vecFields)) {
        m_fut = std::async(std::launch::async, [this, nPort] { run(nPort); });
        REQUIRE(pumpUntil([this] { return m_bReady.load() || m_bFailed.load(); }, 10000));
        REQUIRE_FALSE(m_bFailed.load());
    }
    ~EventSink() {
        m_bStop = true;
        if (m_fut.valid()) m_fut.wait();
    }
    // 20261020 ZJH 收到的、类型号以 strTypeSuffix 结尾的事件
    std::vector<EventRow> of(const std::string& strTypeSuffix) {
        std::lock_guard<std::mutex> lk(m_mtx);
        std::vector<EventRow> vec;
        for (const EventRow& r : m_vecRows) {
            if (r.strType.size() >= strTypeSuffix.size() && r.strType.compare(r.strType.size() - strTypeSuffix.size(), strTypeSuffix.size(), strTypeSuffix) == 0) vec.push_back(r);
        }
        return vec;
    }
    // 20261020 ZJH 主线程泵着等到某类事件来了几条
    bool waitCount(const std::string& strTypeSuffix, std::size_t n, int nMaxMs) {
        return pumpUntil([&] { return of(strTypeSuffix).size() >= n; }, nMaxMs);
    }

private:
    static void onEvent(UA_Client*, UA_UInt32, void*, UA_UInt32, void* pMon, size_t nFields, UA_Variant* pFields) {
        auto* self = static_cast<EventSink*>(pMon);
        EventRow r;
        if (nFields > 0) r.strType = textOfVariant(pFields[0]);
        if (nFields > 1) r.strSource = textOfVariant(pFields[1]);
        if (nFields > 2) r.strSourceNode = textOfVariant(pFields[2]);
        for (std::size_t i = 3; i < nFields; ++i) r.vecFields.push_back(textOfVariant(pFields[i]));
        std::lock_guard<std::mutex> lk(self->m_mtx);
        self->m_vecRows.push_back(std::move(r));
    }
    void run(quint16 nPort) {
        try {
            UaClient c(nPort);
            UA_CreateSubscriptionRequest req = UA_CreateSubscriptionRequest_default();
            req.requestedPublishingInterval = 20.0;   // 20261020 ZJH 快一点
            UA_CreateSubscriptionResponse sub = UA_Client_Subscriptions_create(c.p, req, nullptr, nullptr, nullptr);
            REQUIRE(sub.responseHeader.serviceResult == UA_STATUSCODE_GOOD);
            std::vector<UA_QualifiedName> vecPath;   // 20261020 ZJH 每个选择子句一段路径
            vecPath.push_back(UA_QUALIFIEDNAME(0, const_cast<char*>("EventType")));
            vecPath.push_back(UA_QUALIFIEDNAME(0, const_cast<char*>("SourceName")));
            vecPath.push_back(UA_QUALIFIEDNAME(0, const_cast<char*>("SourceNode")));
            for (const std::string& s : m_vecFields) vecPath.push_back(UA_QUALIFIEDNAME(2, const_cast<char*>(s.c_str())));
            std::vector<UA_SimpleAttributeOperand> vecSel(vecPath.size());
            for (std::size_t i = 0; i < vecPath.size(); ++i) {
                UA_SimpleAttributeOperand_init(&vecSel[i]);
                vecSel[i].typeDefinitionId = UA_NODEID_NUMERIC(0, UA_NS0ID_BASEEVENTTYPE);
                vecSel[i].browsePathSize = 1;
                vecSel[i].browsePath = &vecPath[i];
                vecSel[i].attributeId = UA_ATTRIBUTEID_VALUE;
            }
            UA_EventFilter filter;
            UA_EventFilter_init(&filter);
            filter.selectClauses = vecSel.data();
            filter.selectClausesSize = vecSel.size();
            UA_MonitoredItemCreateRequest item;
            UA_MonitoredItemCreateRequest_init(&item);
            const std::string strVs = "1.VisionSystem";
            item.itemToMonitor.nodeId = sid(strVs);
            item.itemToMonitor.attributeId = UA_ATTRIBUTEID_EVENTNOTIFIER;
            item.monitoringMode = UA_MONITORINGMODE_REPORTING;
            item.requestedParameters.filter.encoding = UA_EXTENSIONOBJECT_DECODED;
            item.requestedParameters.filter.content.decoded.data = &filter;
            item.requestedParameters.filter.content.decoded.type = &UA_TYPES[UA_TYPES_EVENTFILTER];
            item.requestedParameters.queueSize = 64;
            item.requestedParameters.discardOldest = true;
            UA_MonitoredItemCreateResult mr = UA_Client_MonitoredItems_createEvent(c.p, sub.subscriptionId, UA_TIMESTAMPSTORETURN_BOTH, item, this, onEvent, nullptr);
            REQUIRE(mr.statusCode == UA_STATUSCODE_GOOD);
            UA_MonitoredItemCreateResult_clear(&mr);
            m_bReady = true;
            while (!m_bStop.load()) UA_Client_run_iterate(c.p, 20);   // 20261020 ZJH 收到停为止
        } catch (...) {
            m_bFailed = true;
            throw;
        }
    }
    std::vector<std::string> m_vecFields;   // 20261020 ZJH 要的 ns=2 字段
    std::future<void>        m_fut;         // 20261020 ZJH 线程
    std::atomic<bool>        m_bReady{false}, m_bFailed{false}, m_bStop{false};
    std::mutex               m_mtx;
    std::vector<EventRow>    m_vecRows;
};

// 20261020 ZJH 假产线（起停都成；单次运行的参与工位 = 甲）
struct OpLine {
    bool bStarted = false;
    LineSteps steps() {
        LineSteps s;
        s.fnAssemble = [this](QString*) { bStarted = false; return true; };
        s.fnStart = [this](bool, QString*) { bStarted = true; return true; };
        s.fnStop = [this] { bStarted = false; };
        s.fnRelease = [this] { bStarted = false; };
        s.fnStarted = [this] { return bStarted; };
        s.fnHasStations = [] { return true; };
        s.fnBusyAction = [] { return QString(); };
        s.fnQuiesce = [] {};
        s.fnJobStations = [] { return QStringList{QStringLiteral("甲")}; };
        s.fnSingleStart = [this](const QStringList&, QString*) { bStarted = true; return true; };
        s.fnSingleStop = [this] { bStarted = false; };
        s.fnSetIterParams = [](const QVector<quartz::vision::LineIterParam>&, QString*) { return true; };
        return s;
    }
};

// 20261020 ZJH 结果区一项：甲.测.<ref> → <名字>（DINT）
quartz::vision::ExposeItem item(const char* szRef, const char* szName, int nSlot, quartz::vision::ExposeType eType = quartz::vision::ExposeType::DInt) {
    quartz::vision::ExposeItem it;
    it.eKind = quartz::vision::ExposeKind::Result;
    it.strStation = QStringLiteral("甲");
    it.strNode = QStringLiteral("测");
    it.strRef = QString::fromUtf8(szRef);
    it.strName = QString::fromUtf8(szName);
    it.eType = eType;
    it.nSlot = nSlot;
    return it;
}

// 20261020 ZJH 宿主 + 运行时 + 汇集器 + 方案库（a = 1 号、b = 2 号；开机准备着 1 号）。bRecipes 假 = 不接换型管理器（跑的方案不在方案库：准备着的是 0 号）
struct OpRig {
    QTemporaryDir                 dirRecipes;
    quartz::vision::Solution      sol = quartz::vision::Solution::makeEmpty(QStringLiteral("a"));
    quartz::vision::LineResultHub hub;
    OpLine                        line;
    LineRuntime                   rt;
    std::unique_ptr<quartz::vision::RecipeManager> pMgr;
    std::unique_ptr<CommPluginHost> pHost;
    quint16                       nPort = 0;
    explicit OpRig(bool bRecipes = true) {
        REQUIRE(dirRecipes.isValid());
        rt.setSteps(line.steps());
        rt.setResultHub(&hub);
        hub.setLayout({item("width", "宽度", 0)});
        if (bRecipes) {   // 20261020 ZJH 方案库：两份空方案
            for (const QString& strName : {QStringLiteral("a"), QStringLiteral("b")}) {
                QFile f(dirRecipes.filePath(strName + QStringLiteral(".json")));
                REQUIRE(f.open(QIODevice::WriteOnly));
                f.write(QStringLiteral("{\"name\":\"%1\",\"stations\":[]}").arg(strName).toUtf8());
            }
            pMgr = std::make_unique<quartz::vision::RecipeManager>(sol, dirRecipes.filePath(QStringLiteral("a.json")));
            pMgr->setLoader([](const QString& strPath, quartz::vision::Solution* pOut, QString*) {
                *pOut = quartz::vision::Solution::makeEmpty(QFileInfo(strPath).completeBaseName());
                return true;
            });
            rt.attachRecipeManager(pMgr.get());
            pMgr->rescan(dirRecipes.path());
        }
        pHost = std::make_unique<CommPluginHost>(&rt, &hub);
        pHost->loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/comm"));
        pHost->setRecipeSource([bRecipes] {
            if (!bRecipes) return QVector<CommRecipeEntry>();   // 20261020 ZJH 没有方案库
            return QVector<CommRecipeEntry>{CommRecipeEntry{1, QStringLiteral("a"), false}, CommRecipeEntry{2, QStringLiteral("b"), false}};   // 20261020 ZJH 准备着的由运行时判
        });
        pHost->refreshRecipes();
        REQUIRE(rt.boot(false, nullptr));
        nPort = freePort();
    }
    ~OpRig() { pHost.reset(); }
    // 20261020 ZJH 加一个 opcua 实例并起（端口用本夹具的；返回起没起来）
    bool add(int nId, const QJsonObject& objMore, quint32 nAccess = kCommAccessMonitor | kCommAccessControl, QString* pErr = nullptr) {
        CommInstanceConfig c;
        c.nId = nId;
        c.strPlugin = QStringLiteral("opcua");
        c.strName = QStringLiteral("ua-%1").arg(nId);
        c.nAccess = nAccess;
        c.objParams = QJsonObject{{QStringLiteral("port"), static_cast<int>(nPort)}};
        for (auto it = objMore.begin(); it != objMore.end(); ++it) c.objParams.insert(it.key(), it.value());
        QString strErr;
        REQUIRE_MESSAGE(pHost->addInstance(c, &strErr) == nId, strErr.toStdString());
        const bool bOk = pHost->startInstance(nId, &strErr);
        if (pErr) *pErr = strErr;
        return bOk;
    }
    void run(LineCommand eCmd) {
        bool bDone = false, bOk = false;   // 20261020 ZJH 回调来了没有、成没成
        rt.submit(eCmd, LineCaller{LineSource::Ui, QStringLiteral("tester")}, quartz::vision::LineArgs{}, [&](const LineResult& r) { bOk = r.bOk; bDone = true; });
        REQUIRE(pumpUntil([&bDone] { return bDone; }, 5000));
        REQUIRE(bOk);   // 20261020 ZJH 被拒（例如控制级实例运行着、产线受控）就别往下测
    }
    // 20261020 ZJH 甲交来一条记录：宽度 = nWidth（bValid 假 = 这一轮没算到）
    void feed(bool bOk, int nWidth, bool bValid = true) {
        quartz::vision::RunRecord r;
        r.strStation = QStringLiteral("甲");
        r.bHasFrame = true;
        r.bOk = bOk;
        quartz::vision::ExposedValue ev;
        ev.strNode = QStringLiteral("测");
        ev.strRef = QStringLiteral("width");
        ev.value = nWidth;
        ev.nFlags = bValid ? (quartz::vision::exposeflag::kValid | quartz::vision::exposeflag::kComputed) : quartz::vision::exposeflag::kComputed;
        r.vecExposed = {ev};
        hub.onRecord(r);
    }
    QString log(int nId) const { return pHost->instanceLog(nId).join(QLatin1Char('\n')); }
};

const std::string kAsm = "1.VisionSystem.VisionStateMachine.AutomaticModeStateMachine";   // 20261020 ZJH 自动模式状态机
const std::string kVsm = "1.VisionSystem.VisionStateMachine";                             // 20261020 ZJH 视觉状态机
const std::string kSi = "1.VisionCompanion.SystemInfo";                                   // 20261020 ZJH SystemInfo
const std::string kRm = "1.VisionSystem.RecipeManagement";                                // 20261020 ZJH 配方管理
const std::string kResM = "1.VisionSystem.ResultManagement";                              // 20261020 ZJH 结果管理

}   // namespace

TEST_CASE("Q15g-P2 opcua plugin: the server mirrors the state machines and SystemInfo, and the standard start and stop methods drive the line") {
    OpRig rig;
    QString strErr;
    REQUIRE_MESSAGE(rig.add(1, QJsonObject(), kCommAccessMonitor | kCommAccessControl, &strErr), strErr.toStdString());
    INFO(rig.log(1).toStdString());
    EventSink sink(rig.nPort, {"FromState", "ToState", "JobId"});   // 20261020 ZJH 订阅 VisionSystem
    const CallOut oStart = inWorker([&] {
        UaClient c(rig.nPort);
        CHECK(c.text(kVsm + ".CurrentState") == "Operational");
        CHECK(c.text(kAsm + ".CurrentState") == "Ready");
        CHECK(c.num(kSi + ".CurrentState.Id") == 6);
        CHECK(c.str(kSi + ".CurrentState") == "Ready");
        CHECK(c.strs(kSi + ".PreparedRecipeIds") == std::vector<std::string>{"1"});
        CHECK(c.flag("1.Recipe.1.IsPrepared"));
        CHECK_FALSE(c.flag("1.Recipe.2.IsPrepared"));
        CHECK(c.flag("1.JobExecutor.1.IsActive"));
        CHECK(c.displayName("1.JobExecutor.1.Result.0") == "宽度");   // 20261020 ZJH LatestResult 按结果区清单建（取舍 G-i）
        CHECK(c.displayName("1.Recipe.0").empty());   // 20261020 ZJH 准备着方案库里的配方：没有 0 号（取舍 G-q）
        CHECK(c.browseName("1.VisionSystem") == std::pair<int, std::string>{1, "VisionSystem"});   // 20261020 ZJH Q15g 评审 B-I4：同 MERLIC 的 1:VisionSystem
        CHECK(c.browseName(kVsm) == std::pair<int, std::string>{2, "VisionStateMachine"});         // 20261020 ZJH 标准名在 ns=2
        CHECK(c.browseName("1.VisionCompanion") == std::pair<int, std::string>{3, "VisionCompanion"});
        return call(c, kAsm, kAsm + ".StartContinuous", startArgs("M-1"));
    });
    CHECK(oStart.sc == UA_STATUSCODE_GOOD);
    REQUIRE(oStart.vecStr.size() == 2);
    CHECK_FALSE(oStart.vecStr[0].empty());   // 20261020 ZJH JobId
    CHECK(oStart.nError == 0);
    CHECK(rig.rt.state() == LineState::Running);
    // 20261020 ZJH 事件：StateChanged 来源是视觉状态机、JobStarted 来源是自动模式状态机，都经 HasEventSource 到了 VisionSystem 的订阅（取舍 G-u）
    REQUIRE(sink.waitCount("JobStartedEventType", 1, 5000));
    CHECK(sink.of("JobStartedEventType").front().strSource == "AutomaticModeStateMachine");
    CHECK(sink.of("JobStartedEventType").front().strSourceNode == kAsm);   // 20261020 ZJH 来源节点（取舍 G-u）
    CHECK(sink.of("JobStartedEventType").front().vecFields[2] == oStart.vecStr[0]);
    REQUIRE(sink.waitCount("StateChangedEventType", 1, 5000));
    const EventRow evState = sink.of("StateChangedEventType").back();
    CHECK(evState.strSource == "VisionStateMachine");
    CHECK(evState.strSourceNode == kVsm);
    CHECK(evState.vecFields[0] == "Ready");
    CHECK(evState.vecFields[1] == "ContinuousExecution");
    // 20261020 ZJH 运行中再开始：状态不对 BadNotExecutable；LastTransition 只写变了的那个状态机（Q15g 评审 B-M1）
    const CallOut oAgain = inWorker([&] {
        UaClient c(rig.nPort);
        waitFor([&] { return c.text(kAsm + ".CurrentState") == "ContinuousExecution"; }, 3000);
        CHECK(c.text(kAsm + ".LastTransition") == "ReadyToContinuousExecution");
        CHECK(c.text(kVsm + ".LastTransition").empty());   // 20261020 ZJH 视觉状态机一直是 Operational
        return call(c, kAsm, kAsm + ".StartContinuous", startArgs());
    });
    CHECK(oAgain.sc == UA_STATUSCODE_BADNOTEXECUTABLE);
    const CallOut oStop = inWorker([&] {
        UaClient c(rig.nPort);
        return call(c, kAsm, kAsm + ".Stop", {inInt(7), inStr("operator stop")});
    });
    CHECK(oStop.sc == UA_STATUSCODE_GOOD);
    CHECK(oStop.nError == 0);
    CHECK(rig.rt.state() == LineState::Ready);
    CHECK(rig.log(1).contains(QStringLiteral("Cause 7")));   // 20261020 ZJH Q15g 评审 B-M4：Cause 非 0 记日志（照 MERLIC）
    // 20261020 ZJH 作业参数非空：不支持（Error −0x2D01）；RecipeId 给成 Int32：BadInvalidArgument（Q15g 评审 A-I4：不当成「没带」去跑错配方）
    inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.text(kAsm + ".CurrentState") == "Ready"; }, 3000));   // 20261020 ZJH Q15g 评审 B-M8：插件跟上了再调
        std::vector<UA_Variant> in = startArgs();
        UA_Variant_clear(&in[4]);
        in[4] = inInt(42);
        CHECK(call(c, kAsm, kAsm + ".StartSingleJob", std::move(in)).nError == -0x2D01);
        CHECK(call(c, kAsm, kAsm + ".StartSingleJob", {inStr(""), inStr(""), inInt(1), inStr(""), inEmpty()}).sc == UA_STATUSCODE_BADINVALIDARGUMENT);
        CHECK(call(c, kAsm, kAsm + ".StartSingleJob", {inStr("")}).sc == UA_STATUSCODE_BADARGUMENTSMISSING);
        CHECK(call(c, kAsm, kAsm + ".Stop", {inInt(0), inStr(""), inStr("")}).sc == UA_STATUSCODE_BADTOOMANYARGUMENTS);
        CHECK(call(c, kAsm, kAsm + ".StartSingleJob", startArgs("", "03")).nError == -0x2D01);   // 20261020 ZJH 前导零的号不收
        CHECK(call(c, kAsm, kAsm + ".StartSingleJob", startArgs("", "0")).nError == -0x2D01);    // 20261020 ZJH 准备着方案库的配方时 "0" 不是号
        CHECK(call(c, kAsm, kAsm + ".StartSingleJob", startArgs("\xFF\xFE")).sc == UA_STATUSCODE_BADINVALIDARGUMENT);   // 20261020 ZJH 不是 UTF-8（Q15g 评审 A-M6）
        return 0;
    });
    CHECK(rig.rt.state() == LineState::Ready);   // 20261020 ZJH 上面都没起作业
    for (const EventRow& r : sink.of("StateChangedEventType")) CHECK(r.vecFields[0] != r.vecFields[1]);   // 20261020 ZJH 只变状态码 / 忙标志不发（Q15g 评审 A-M4）
    // 20261020 ZJH 入参全给空 Variant = 都没填（Q15g 评审 B-M9）：照常起一单
    const CallOut oEmpty = inWorker([&] {
        UaClient c(rig.nPort);
        return call(c, kAsm, kAsm + ".StartSingleJob", {inEmpty(), inEmpty(), inEmpty(), inEmpty(), inEmpty()});
    });
    CHECK(oEmpty.sc == UA_STATUSCODE_GOOD);
    CHECK(oEmpty.nError == 0);
    REQUIRE(pumpUntil([&] { return rig.rt.state() == LineState::SingleExecution; }, 5000));
    rig.feed(true, 1);   // 20261020 ZJH 收掉这一单
    CHECK(pumpUntil([&] { return rig.rt.state() == LineState::Ready; }, 5000));
}

TEST_CASE("Q15g-P2 opcua plugin: method answers come back within milliseconds, not on the library's one-second tick") {
    OpRig rig;
    REQUIRE(rig.add(1, QJsonObject()));
    inWorker([&] {
        UaClient c(rig.nPort);
        // 20261020 ZJH Q15g 评审 A-S2（取舍 G-e）：库缺省每 1 s 才把异步结果发出去；改了周期之后当场回的方法应在几毫秒内到
        for (int i = 0; i < 5; ++i) {
            QElapsedTimer t;
            t.start();
            CHECK(call(c, kResM, kResM + ".GetResultById", {inStr("99")}).sc == UA_STATUSCODE_BADNOTFOUND);   // 20261020 ZJH 纯查询
            CHECK(t.elapsed() < 300);
            t.restart();
            CHECK(call(c, kAsm, kAsm + ".Stop", {inInt(0), inStr("")}).sc == UA_STATUSCODE_BADNOTEXECUTABLE);   // 20261020 ZJH 状态不对当场拒
            CHECK(t.elapsed() < 300);
        }
        return 0;
    });
}

TEST_CASE("Q15g-P3 opcua plugin: results land in the Results folder, GetResultById and GetResultListFiltered find them, and ResultReady events carry the result id") {
    OpRig rig;
    // 20261020 ZJH 只监视：控制级实例运行着时产线算受控，界面来源的开始会被拒（这一例从界面起作业）
    REQUIRE(rig.add(1, QJsonObject{{QStringLiteral("resultsCount"), 2}}, kCommAccessMonitor));
    EventSink sink(rig.nPort, {"ResultId", "ResultState"});
    rig.run(LineCommand::StartContinuous);
    rig.feed(true, 41);
    rig.feed(true, 42);
    rig.feed(false, 43);
    REQUIRE(sink.waitCount("ResultReadyEventType", 3, 10000));
    const std::vector<EventRow> vecRes = sink.of("ResultReadyEventType");
    CHECK(vecRes[0].vecFields[0] == "1");   // 20261020 ZJH 第一条是 1 号（Q15g 评审 B-I5：核号，不只核「收到了」）
    CHECK(vecRes[2].vecFields[0] == "3");
    CHECK(vecRes[0].strSource == "AutomaticModeStateMachine");
    inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.str(kSi + ".LatestResultId") == "3"; }, 3000));   // 20261020 ZJH Q15g 评审 B-M8：插件跟上了再读
        // 20261020 ZJH Results 文件夹只留 2 条：1 号被挤掉，2、3 号在
        CHECK(c.status("1.Result.1.ResultState") != UA_STATUSCODE_GOOD);
        CHECK(c.num("1.Result.2.ResultState") == 1);
        CHECK(c.str("1.Result.3.InternalRecipeId") == "1");
        // 20261020 ZJH GetResultById：宿主留着的都能取
        const CallOut o = call(c, kResM, kResM + ".GetResultById", {inStr("1")});
        CHECK(o.sc == UA_STATUSCODE_GOOD);
        CHECK(o.nError == 0);
        REQUIRE(o.vecStr.size() == 8);
        CHECK(o.vecStr[0] == "1");   // 20261020 ZJH ResultState Completed
        CHECK(o.vecStr[6] == "[1]");  // 20261020 ZJH ResultContent 一项
        CHECK(call(c, kResM, kResM + ".GetResultById", {inStr("99")}).sc == UA_STATUSCODE_BADNOTFOUND);
        // 20261020 ZJH GetResultListFiltered：不论状态三条；分页取第二条起
        const CallOut l = call(c, kResM, kResM + ".GetResultListFiltered", {inInt(0), inStr(""), inUInt(0), inUInt(0)});
        REQUIRE(l.vecStr.size() == 4);
        CHECK(l.vecStr[0] == "true");
        CHECK(l.vecStr[1] == "3");
        CHECK(l.vecStr[2] == "[3]:1,2,3");
        const CallOut l2 = call(c, kResM, kResM + ".GetResultListFiltered", {inInt(0), inStr(""), inUInt(1), inUInt(1)});
        REQUIRE(l2.vecStr.size() == 4);
        CHECK(l2.vecStr[0] == "false");   // 20261020 ZJH 没取完
        CHECK(l2.vecStr[2] == "[1]:2");
        // 20261020 ZJH 号的类型给错（UInt32 当 Int32）：BadInvalidArgument（取舍 G-p：不做隐式转换）
        CHECK(call(c, kResM, kResM + ".GetResultListFiltered", {inUInt(0), inStr(""), inUInt(0), inUInt(0)}).sc == UA_STATUSCODE_BADINVALIDARGUMENT);
        return 0;
    });
}

TEST_CASE("Q15g-P4 opcua plugin: the deque JobExecutor queues results, DequeueResult moves the oldest into LatestResult, and an empty queue times out") {
    OpRig rig;
    REQUIRE(rig.add(1, QJsonObject{{QStringLiteral("timeoutMs"), 300}}));
    const CallOut oStart = inWorker([&] {
        UaClient c(rig.nPort);
        return call(c, "1.JobExecutor.1", "1.JobExecutor.1.StartContinuousJob", {});
    });
    REQUIRE(oStart.nError == 0);
    rig.feed(true, 7);
    rig.feed(true, 8);
    rig.feed(true, 9);
    inWorker([&] {
        UaClient c(rig.nPort);
        waitFor([&] { return c.num("1.JobExecutor.1.QueuedResultsCount") == 3; }, 3000);
        CHECK(c.num("1.JobExecutor.1.QueuedResultsCount") == 3);
        CHECK(c.status("1.JobExecutor.1.Result.0") == UA_STATUSCODE_BADNODATA);   // 20261020 ZJH 还没出过队：没有值
        CHECK(call(c, "1.JobExecutor.1", "1.JobExecutor.1.DequeueResult", {}).nError == 0);
        CHECK(c.num("1.JobExecutor.1.Result.0") == 7);   // 20261020 ZJH 最旧的先出
        CHECK(c.num("1.JobExecutor.1.QueuedResultsCount") == 2);
        CHECK(call(c, "1.JobExecutor.1", "1.JobExecutor.1.DequeueResult", {}).nError == 0);
        CHECK(call(c, "1.JobExecutor.1", "1.JobExecutor.1.DequeueResult", {}).nError == 0);
        CHECK(c.num("1.JobExecutor.1.Result.0") == 9);
        QElapsedTimer t;
        t.start();
        CHECK(call(c, "1.JobExecutor.1", "1.JobExecutor.1.DequeueResult", {}).nError == -0x2D21);   // 20261020 ZJH 队空：等到时限（取舍 G-s：等结果超时 0x2D21）
        CHECK(t.elapsed() >= 250);
        CHECK(t.elapsed() < 2000);
        return 0;
    });
    // 20261020 ZJH 队空时先调出队、结果后到：等着的那个拿到它（satisfyWaiters 的出队分支）
    auto fut = std::async(std::launch::async, [&] {
        UaClient c(rig.nPort);
        const long long nErr = call(c, "1.JobExecutor.1", "1.JobExecutor.1.DequeueResult", {}).nError;
        return std::make_pair(nErr, c.num("1.JobExecutor.1.Result.0"));
    });
    pumpFor(100);        // 20261020 ZJH 让调用先到（时限 300 ms 内）
    rig.feed(true, 21);
    REQUIRE(pumpUntil([&] { return fut.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready; }, 10000));
    const auto prWait = fut.get();
    CHECK(prWait.first == 0);
    CHECK(prWait.second == 21);
    // 20261020 ZJH 停下回到就绪：不活动的执行器（2 号没准备）什么都不许（Q15g 评审 A-I6 / B-I5：在 Ready 下核，状态表本身不拒）
    inWorker([&] {
        UaClient c(rig.nPort);
        CHECK(call(c, kAsm, kAsm + ".Stop", {inInt(0), inStr("")}).nError == 0);
        REQUIRE(waitFor([&] { return c.text(kAsm + ".CurrentState") == "Ready"; }, 3000));
        CHECK(call(c, "1.JobExecutor.2", "1.JobExecutor.2.StartSingleJob", {}).sc == UA_STATUSCODE_BADNOTEXECUTABLE);
        CHECK(call(c, "1.JobExecutor.2", "1.JobExecutor.2.DequeueResult", {}).sc == UA_STATUSCODE_BADNOTEXECUTABLE);
        CHECK(call(c, "1.JobExecutor.1", "1.JobExecutor.1.StartSingleJob", {inStr("")}).sc == UA_STATUSCODE_BADTOOMANYARGUMENTS);   // 20261020 ZJH 没开 MeasId 入参
        return 0;
    });
}

TEST_CASE("Q15g-P4 opcua plugin: the MeasId, PartId and Timeout argument switches add arguments in order, and a negative timeout is clamped to zero") {
    OpRig rig;
    REQUIRE(rig.add(1, QJsonObject{{QStringLiteral("timeoutMs"), 5000}, {QStringLiteral("useMeasIdArg"), true}, {QStringLiteral("usePartIdArg"), true},
                                   {QStringLiteral("useTimeoutArg"), true}}));
    const CallOut oStart = inWorker([&] {
        UaClient c(rig.nPort);
        CHECK(call(c, "1.JobExecutor.1", "1.JobExecutor.1.StartSingleJob", {inInt(9), inStr("P-9")}).sc == UA_STATUSCODE_BADINVALIDARGUMENT);   // 20261020 ZJH MeasId 要 String
        return call(c, "1.JobExecutor.1", "1.JobExecutor.1.StartSingleJob", {inStr("M-9"), inStr("P-9")});
    });
    REQUIRE(oStart.nError == 0);
    REQUIRE(pumpUntil([&] { return rig.rt.state() == LineState::SingleExecution; }, 5000));
    rig.feed(true, 33);   // 20261020 ZJH 这一单齐了
    inWorker([&] {
        UaClient c(rig.nPort);
        CHECK(call(c, "1.JobExecutor.1", "1.JobExecutor.1.DequeueResult", {inInt(3000)}).nError == 0);   // 20261020 ZJH Timeout 入参
        CHECK(c.num("1.JobExecutor.1.Result.0") == 33);
        CHECK(c.str("1.JobExecutor.1.LatestResult.MeasId") == "M-9");   // 20261020 ZJH 入参位置：MeasId 在前、PartId 在后
        CHECK(c.str("1.JobExecutor.1.LatestResult.PartId") == "P-9");
        QElapsedTimer t;
        t.start();
        CHECK(call(c, "1.JobExecutor.1", "1.JobExecutor.1.DequeueResult", {inInt(-5)}).nError == -0x2D21);   // 20261020 ZJH 负的时限钳到 0：当场超时
        CHECK(t.elapsed() < 300);
        CHECK(call(c, "1.JobExecutor.1", "1.JobExecutor.1.DequeueResult", {inUInt(5)}).sc == UA_STATUSCODE_BADINVALIDARGUMENT);   // 20261020 ZJH Timeout 要 Int32
        return 0;
    });
}

TEST_CASE("Q15g-P4 opcua plugin: StartSingleJobSync returns this job's result values as output arguments, and times out on its own limit after the job starts") {
    OpRig rig;
    REQUIRE(rig.add(1, QJsonObject{{QStringLiteral("mode"), QStringLiteral("sync")}, {QStringLiteral("timeoutMs"), 5000}, {QStringLiteral("useTimeoutArg"), true},
                                   {QStringLiteral("resultMetadata"), true}}));
    auto fut = std::async(std::launch::async, [&] {   // 20261020 ZJH 客户端：一次调用等到结果
        UaClient c(rig.nPort);
        return call(c, "1.JobExecutor.1", "1.JobExecutor.1.StartSingleJobSync", {inInt(5000)});
    });
    REQUIRE(pumpUntil([&] { return rig.rt.state() == LineState::SingleExecution; }, 10000));   // 20261020 ZJH 单次跑起来了
    rig.feed(true, 77);   // 20261020 ZJH 甲交来：这一单齐了
    REQUIRE(pumpUntil([&] { return fut.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready; }, 10000));
    const CallOut o = fut.get();
    CHECK(o.sc == UA_STATUSCODE_GOOD);
    REQUIRE(o.vecStr.size() == 3);   // 20261020 ZJH 宽度 + Metadata + Error
    CHECK(o.vecStr[0] == "77");
    CHECK(o.vecStr[1].find("\"resultId\":1") != std::string::npos);
    CHECK(o.nError == 0);
    // 20261020 ZJH Q15g 评审 A-I5 / B-S1：不出结果——时限从作业起来那一刻算（300 ms），不是「30 s + 时限」
    const CallOut oTimeout = inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.text(kAsm + ".CurrentState") == "Ready"; }, 3000));
        QElapsedTimer t;
        t.start();
        CallOut r = call(c, "1.JobExecutor.1", "1.JobExecutor.1.StartSingleJobSync", {inInt(300)});
        CHECK(t.elapsed() >= 250);
        CHECK(t.elapsed() < 3000);
        return r;
    });
    CHECK(oTimeout.sc == UA_STATUSCODE_GOOD);
    REQUIRE(oTimeout.vecStr.size() == 3);   // 20261020 ZJH 出参个数照声明（值空）
    CHECK(oTimeout.vecStr[0].empty());
    CHECK(oTimeout.nError == -0x2D21);
    // 20261020 ZJH 不活动的执行器也有这个方法（Q15g 评审 B-I4），调了 BadNotExecutable
    inWorker([&] {
        UaClient c(rig.nPort);
        CHECK(call(c, "1.JobExecutor.2", "1.JobExecutor.2.StartSingleJobSync", {inInt(100)}).sc == UA_STATUSCODE_BADNOTEXECUTABLE);
        return 0;
    });
    rig.feed(true, 1);   // 20261020 ZJH 把超时的那一单收掉（回到就绪再拆夹具）
    CHECK(pumpUntil([&] { return rig.rt.state() == LineState::Ready; }, 5000));
}

TEST_CASE("Q15g-P4 opcua plugin: preparing and unpreparing recipes through RecipeManagement and the recipe objects moves IsPrepared, IsActive and PreparedRecipeIds and raises the recipe events") {
    OpRig rig;
    REQUIRE(rig.add(1, QJsonObject()));
    EventSink sink(rig.nPort, {"RecipeId", "FromState", "ToState"});
    // 20261020 ZJH 1 号执行器先排一条（Q15g 评审 A-M5：换型后它的队列要清空，再准备回来不先出队上一轮的旧结果）
    REQUIRE(inWorker([&] {
                UaClient c(rig.nPort);
                return call(c, "1.JobExecutor.1", "1.JobExecutor.1.StartContinuousJob", {});
            }).nError == 0);
    rig.feed(true, 3);
    inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.num("1.JobExecutor.1.QueuedResultsCount") == 1; }, 3000));
        CHECK(call(c, kAsm, kAsm + ".Stop", {inInt(0), inStr("")}).nError == 0);
        REQUIRE(waitFor([&] { return c.text(kAsm + ".CurrentState") == "Ready"; }, 3000));
        return 0;
    });
    const CallOut oPrep = inWorker([&] {
        UaClient c(rig.nPort);
        return call(c, kRm, kRm + ".PrepareRecipe", {inStr("2"), inStr("")});
    });
    CHECK(oPrep.sc == UA_STATUSCODE_GOOD);
    REQUIRE(oPrep.vecStr.size() == 3);
    CHECK(oPrep.vecStr[0] == "2");      // 20261020 ZJH InternalIdOut
    CHECK(oPrep.vecStr[1] == "true");   // 20261020 ZJH IsCompleted
    CHECK(oPrep.nError == 0);
    REQUIRE(sink.waitCount("RecipePreparedEventType", 1, 5000));
    REQUIRE(sink.waitCount("RecipeUnpreparedEventType", 1, 5000));
    CHECK(sink.of("RecipeUnpreparedEventType").front().vecFields[0] == "1");   // 20261020 ZJH 先卸旧
    CHECK(sink.of("RecipePreparedEventType").front().vecFields[0] == "2");     // 20261020 ZJH 再备新
    inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.strs(kSi + ".PreparedRecipeIds") == std::vector<std::string>{"2"}; }, 3000));
        CHECK(c.flag("1.Recipe.2.IsPrepared"));
        CHECK_FALSE(c.flag("1.Recipe.1.IsPrepared"));
        CHECK(c.flag("1.JobExecutor.2.IsActive"));
        CHECK_FALSE(c.flag("1.JobExecutor.1.IsActive"));
        CHECK(c.num("1.JobExecutor.1.QueuedResultsCount") == 0);   // 20261020 ZJH 不活动了：队列清空
        CHECK(c.strs("1.Recipe.2.ResultsInfo") == std::vector<std::string>{"宽度:Int32"});
        CHECK(c.strs("1.Recipe.1.ResultsInfo").empty());
        // 20261020 ZJH 配方对象自己的 Prepare：换回 1 号
        const CallOut o1 = call(c, "1.Recipe.1", "1.Recipe.1.Prepare", {});
        CHECK(o1.vecStr.size() == 2);
        CHECK(o1.nError == 0);
        REQUIRE(waitFor([&] { return c.strs(kSi + ".PreparedRecipeIds") == std::vector<std::string>{"1"}; }, 3000));
        // 20261020 ZJH 卸载没给号：卸此刻准备着的，InternalIdOut 回它（Q15g 评审 B-M4）
        const CallOut oUn = call(c, kRm, kRm + ".UnprepareRecipe", {inStr(""), inStr("")});
        CHECK(oUn.nError == 0);
        REQUIRE(oUn.vecStr.size() == 2);
        CHECK(oUn.vecStr[0] == "1");
        REQUIRE(waitFor([&] { return c.strs(kSi + ".PreparedRecipeIds").empty(); }, 3000));
        CHECK_FALSE(c.flag("1.JobExecutor.1.IsActive"));
        // 20261020 ZJH 号写错：Error −0x2D01（0 号不在方案库、前导零）
        CHECK(call(c, kRm, kRm + ".PrepareRecipe", {inStr("0"), inStr("")}).nError == -0x2D01);
        CHECK(call(c, kRm, kRm + ".PrepareRecipe", {inStr("02"), inStr("")}).nError == -0x2D01);
        return 0;
    });
    // 20261020 ZJH 换型时配方事件也会让插件重读状态：映射后没变就不发 StateChanged（Q15g 评审 A-M4；变异 O40 补的这条）
    REQUIRE_FALSE(sink.of("StateChangedEventType").empty());   // 20261020 ZJH 换型途中真转换过
    for (const EventRow& r : sink.of("StateChangedEventType")) CHECK(r.vecFields[1] != r.vecFields[2]);
}

TEST_CASE("Q15g-P4 opcua plugin: a free-running JobExecutor overwrites LatestResult per result, and layout or recipe-table changes update nodes in place without losing the value") {
    OpRig rig;
    REQUIRE(rig.add(1, QJsonObject{{QStringLiteral("mode"), QStringLiteral("freeRunning")}}, kCommAccessMonitor));
    rig.run(LineCommand::StartContinuous);
    rig.feed(true, 5);
    inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.num("1.JobExecutor.1.Result.0") == 5; }, 3000));
        CHECK(c.displayName("1.JobExecutor.1.DequeueResult").empty());   // 20261020 ZJH FreeRunning 没有出队
        CHECK(c.displayName("1.JobExecutor.1.QueuedResultsCount").empty());
        return 0;
    });
    // 20261020 ZJH Q15g 评审 A-I2 / B-I3：同一份清单再设一次 → 节点不动、值还在；只改名 → 只改 DisplayName、值还在
    rig.hub.setLayout({item("width", "宽度", 0)});
    pumpFor(100);
    rig.hub.setLayout({item("width", "宽", 0)});
    rig.pHost->setRecipeSource([] {   // 20261020 ZJH 配方表加了一个（RecipesChanged）
        return QVector<CommRecipeEntry>{CommRecipeEntry{1, QStringLiteral("a2"), false}, CommRecipeEntry{2, QStringLiteral("b"), false}, CommRecipeEntry{3, QStringLiteral("c"), false}};
    });
    inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.displayName("1.JobExecutor.1.Result.0") == "宽"; }, 3000));
        REQUIRE(waitFor([&] { return c.str("1.Recipe.3.Description") == "c"; }, 3000));
        CHECK(c.num("1.JobExecutor.1.Result.0") == 5);   // 20261020 ZJH 值没被清掉（节点没重建）
        CHECK(c.displayName("1.JobExecutor.3.Result.0") == "宽");   // 20261020 ZJH 新执行器按此刻的清单建
        CHECK(c.str("1.Recipe.1.Description") == "a2");             // 20261020 ZJH 改名：就地改说明
        return 0;
    });
    // 20261020 ZJH 清单长了 → 加 Result.1；类型变了 → 那一项删了重建（DataType 改不了）；短了 → 删多的
    rig.hub.setLayout({item("width", "宽", 0), item("height", "高度", 1)});
    inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.displayName("1.JobExecutor.1.Result.1") == "高度"; }, 3000));
        CHECK(c.num("1.JobExecutor.1.Result.0") == 5);
        return 0;
    });
    rig.hub.setLayout({item("width", "宽", 0, quartz::vision::ExposeType::Real), item("height", "高度", 1)});
    inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.dataType("1.JobExecutor.1.Result.0") == UA_NS0ID_FLOAT; }, 3000));
        CHECK(c.dataType("1.JobExecutor.1.Result.1") == UA_NS0ID_INT32);
        return 0;
    });
    rig.hub.setLayout({item("width", "宽", 0, quartz::vision::ExposeType::Real)});
    inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.displayName("1.JobExecutor.1.Result.1").empty(); }, 3000));
        return 0;
    });
    rig.hub.setLayout({item("width", "宽", 0)});   // 20261020 ZJH 换回 DINT（下面喂的是整数）
    rig.feed(true, 8);   // 20261020 ZJH 重建过的变量先有个值
    inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.num("1.JobExecutor.1.Result.0") == 8; }, 3000));
        return 0;
    });
    rig.feed(true, 6, false);   // 20261020 ZJH 这一轮没算到
    inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.status("1.JobExecutor.1.Result.0") == UA_STATUSCODE_BADNODATA; }, 3000));   // 20261020 ZJH 无效值：BadNoData，不留上一件的值
        return 0;
    });
}

TEST_CASE("Q15g-P4 opcua plugin: while the UI has taken over, FrontendAccess is active and every method is refused") {
    OpRig rig;
    REQUIRE(rig.add(1, QJsonObject()));   // 20261020 ZJH 控制级：产线受控，界面才谈得上接管
    QString strWhy;
    REQUIRE_MESSAGE(rig.rt.takeOver(QStringLiteral("eng"), quartz::vision::TakeOverOrigin::Manual, &strWhy), strWhy.toStdString());
    inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.str(kSi + ".CurrentState") == "FrontendAccess"; }, 3000));
        CHECK(c.num(kSi + ".CurrentState.Id") == 100);
        CHECK(c.text("1.VisionSystem.VisionStateMachine.FrontendAccessModeStateMachine.CurrentState") == "FrontendAccess");
        CHECK(c.status(kAsm + ".CurrentState") == UA_STATUSCODE_BADSTATENOTACTIVE);   // 20261020 ZJH 自动模式不活动
        CHECK(call(c, kVsm, kVsm + ".Halt", {}).sc == UA_STATUSCODE_BADNOTEXECUTABLE);
        CHECK(call(c, kRm, kRm + ".GetRecipeListFiltered", {inStr(""), inInt(2), inUInt(0), inUInt(0)}).sc == UA_STATUSCODE_BADNOTEXECUTABLE);
        return 0;
    });
    rig.rt.release(quartz::vision::ReleaseReason::Manual);
    inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.str(kSi + ".CurrentState") == "Ready"; }, 3000));
        CHECK(call(c, kRm, kRm + ".GetRecipeListFiltered", {inStr(""), inInt(1), inUInt(0), inUInt(0)}).vecStr.at(2) == "[1]:1");   // 20261020 ZJH 只要准备着的
        return 0;
    });
}

TEST_CASE("Q15g-P3 opcua plugin: resultsCount 0 and visionCompanion off leave those folders out, results stay reachable by id, and named results read name=value") {
    OpRig rig;
    REQUIRE(rig.add(1, QJsonObject{{QStringLiteral("resultsCount"), 0}, {QStringLiteral("visionCompanion"), false}, {QStringLiteral("namedResults"), true}}, kCommAccessMonitor));
    rig.run(LineCommand::StartContinuous);
    rig.feed(true, 1);
    inWorker([&] {
        UaClient c(rig.nPort);
        CHECK(c.displayName("1.VisionSystem.ResultManagement.Results").empty());   // 20261020 ZJH 不建 Results 文件夹
        CHECK(c.displayName("1.VisionCompanion").empty());                          // 20261020 ZJH 不建 VisionCompanion
        CHECK(c.displayName("1.JobExecutor.1").empty());
        CHECK(c.flag("1.Recipe.1.IsPrepared"));                                     // 20261020 ZJH 配方文件夹照常
        REQUIRE(waitFor([&] { return call(c, kResM, kResM + ".GetResultById", {inStr("1")}).nError == 0; }, 3000));
        CHECK(c.displayName("1.Result.1").empty());
        CHECK(call(c, kResM, kResM + ".GetResultById", {inStr("1")}).vecStr.at(6) == "[1]:宽度=1");   // 20261020 ZJH 命名结果：「名=值」的 String 数组（取舍 G-g）
        return 0;
    });
}

TEST_CASE("Q15g-P4 opcua plugin: a solution outside the recipe library shows up as recipe 0 with an active JobExecutor.0") {
    OpRig rig(false);   // 20261020 ZJH 不接换型管理器：准备着的是 0 号
    REQUIRE(rig.add(1, QJsonObject()));
    const CallOut oStart = inWorker([&] {
        UaClient c(rig.nPort);
        CHECK(c.strs(kSi + ".PreparedRecipeIds") == std::vector<std::string>{"0"});   // 20261020 ZJH Q15g 评审 B-I1（取舍 G-q）
        CHECK(c.flag("1.JobExecutor.0.IsActive"));
        CHECK(c.str("1.Recipe.0.Description") == "当前方案（不在方案库）");
        CHECK(call(c, "1.Recipe.0", "1.Recipe.0.Prepare", {}).nError == -0x2D01);   // 20261020 ZJH 0 号准备不了
        return call(c, "1.JobExecutor.0", "1.JobExecutor.0.StartSingleJob", {});
    });
    INFO(rig.log(1).toStdString());
    REQUIRE(oStart.nError == 0);
    REQUIRE(pumpUntil([&] { return rig.rt.state() == LineState::SingleExecution; }, 5000));
    rig.feed(true, 12);
    inWorker([&] {
        UaClient c(rig.nPort);
        REQUIRE(waitFor([&] { return c.num("1.JobExecutor.0.QueuedResultsCount") == 1; }, 3000));
        CHECK(call(c, "1.JobExecutor.0", "1.JobExecutor.0.DequeueResult", {}).nError == 0);
        CHECK(c.num("1.JobExecutor.0.Result.0") == 12);
        return 0;
    });
}

TEST_CASE("Q15g-P2 opcua plugin: a monitor-only instance refuses actions, a second instance on the same port does not start, and a layout change rebuilds LatestResult") {
    OpRig rig;
    REQUIRE(rig.add(1, QJsonObject(), kCommAccessMonitor));
    QString strErr;
    CHECK_FALSE(rig.add(2, QJsonObject(), kCommAccessMonitor, &strErr));   // 20261020 ZJH 同一端口：起不来
    CHECK(strErr.contains(QStringLiteral("开不了")));
    CHECK_FALSE(rig.log(2).contains(QStringLiteral("cannot be shut down")));   // 20261020 ZJH Q15g 评审 A-M7：没起来不 run_shutdown（库不再报误导的错误）
    rig.hub.setLayout({item("width", "宽度", 0), item("height", "高度", 1)});   // 20261020 ZJH 清单换了（R1：LayoutChanged）
    inWorker([&] {
        UaClient c(rig.nPort);
        CHECK(call(c, kVsm, kVsm + ".Halt", {}).sc == UA_STATUSCODE_BADUSERACCESSDENIED);   // 20261020 ZJH 只监视：动作拒
        CHECK(call(c, kRm, kRm + ".GetRecipeListFiltered", {inStr(""), inInt(2), inUInt(0), inUInt(0)}).nError == 0);   // 20261020 ZJH 查询照常
        waitFor([&] { return c.displayName("1.JobExecutor.1.Result.1") == "高度"; }, 3000);
        CHECK(c.displayName("1.JobExecutor.1.Result.1") == "高度");
        CHECK(c.displayName("1.JobExecutor.2.Result.1") == "高度");   // 20261020 ZJH 所有执行器共用一份清单（取舍 G-r）
        // 20261020 ZJH 取舍 G-o：节点管理服务一律拒（匿名客户端删不了插件建的节点）
        UA_DeleteNodesItem del;
        UA_DeleteNodesItem_init(&del);
        const std::string strVictim = "1.JobExecutor.1.Result.0";
        del.nodeId = sid(strVictim);
        del.deleteTargetReferences = true;
        UA_DeleteNodesRequest req;
        UA_DeleteNodesRequest_init(&req);
        req.nodesToDelete = &del;
        req.nodesToDeleteSize = 1;
        UA_DeleteNodesResponse resp = UA_Client_Service_deleteNodes(c.p, req);
        CHECK(resp.responseHeader.serviceResult == UA_STATUSCODE_GOOD);
        REQUIRE(resp.resultsSize == 1);
        CHECK(resp.results[0] == UA_STATUSCODE_BADUSERACCESSDENIED);
        UA_DeleteNodesResponse_clear(&resp);
        CHECK(c.displayName(strVictim) == "宽度");   // 20261020 ZJH 还在
        return 0;
    });
}
