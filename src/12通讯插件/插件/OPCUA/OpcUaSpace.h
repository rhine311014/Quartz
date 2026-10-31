#pragma once
// 20261020 ZJH Q15g-P2（设计 docs/superpowers/specs/2026-10-20-quartz-q15g-opcua-design.md R4、R6，取舍 G-c / G-g / G-i）：OPC UA 插件的地址空间。
// 只在插件线程（以及起实例时、服务器线程还没起之前的界面线程）上用：建 / 删节点、写值、发事件；不碰宿主表。
// 节点 NodeId 一律 ns=1 的字符串，写法照 MERLIC 截图（`1.VisionSystem.VisionStateMachine.CurrentState`、`1.Recipe.3.IsPrepared`、`1.JobExecutor.3.Result.0`、`1.Result.41`）；
// 标准对象的 BrowseName 在 ns=2、VisionCompanion 的在 ns=3（URI 是 Quartz 自己的，不冒充 OPC Foundation / MVTec，取舍 G-c）
#include "OpcUaModel.h"

#include <open62541/server.h>

#include <cstdio>
#include <string>
#include <vector>

namespace quartz::opcua {

// ===========================================================================
// 20261020 ZJH 不分配内存的视图（服务器的建节点 / 写值都深拷贝：被引用的 std::string 活到调用返回即可）
// ===========================================================================
// 20261020 ZJH std::string → UA_String（不拷贝）
inline UA_String uaView(const std::string& s) {
    UA_String r;   // 20261020 ZJH 结果
    r.length = s.size();   // 20261020 ZJH 长度（不含结尾 0）
    r.data = s.empty() ? nullptr : reinterpret_cast<UA_Byte*>(const_cast<char*>(s.data()));   // 20261020 ZJH 指向原串
    return r;   // 20261020 ZJH 交回
}
// 20261020 ZJH ns=1 的字符串 NodeId（不拷贝）
inline UA_NodeId sid(const std::string& s) {
    UA_NodeId id;   // 20261020 ZJH 结果
    id.namespaceIndex = 1;                       // 20261020 ZJH 实例命名空间
    id.identifierType = UA_NODEIDTYPE_STRING;    // 20261020 ZJH 字符串号
    id.identifier.string = uaView(s);            // 20261020 ZJH 指向原串
    return id;   // 20261020 ZJH 交回
}
// 20261020 ZJH BrowseName（不拷贝）
inline UA_QualifiedName qn(UA_UInt16 nNs, const std::string& s) {
    UA_QualifiedName q;   // 20261020 ZJH 结果
    q.namespaceIndex = nNs;   // 20261020 ZJH 命名空间
    q.name = uaView(s);       // 20261020 ZJH 名字
    return q;   // 20261020 ZJH 交回
}
// 20261020 ZJH 不带语言的 LocalizedText（不拷贝）
inline UA_LocalizedText ltext(const std::string& s) {
    UA_LocalizedText t;   // 20261020 ZJH 结果
    t.locale = UA_STRING_NULL;   // 20261020 ZJH 不标语言
    t.text = uaView(s);          // 20261020 ZJH 文字
    return t;   // 20261020 ZJH 交回
}
// 20261020 ZJH UA_String → std::string（拷贝）
inline std::string stdOf(const UA_String& s) { return s.length ? std::string(reinterpret_cast<const char*>(s.data), s.length) : std::string(); }

// 20261020 ZJH ISO 8601 UTC 串（宿主写的 2026-10-20T01:02:03.004Z）→ UA_DateTime；读不出 = 0
inline UA_DateTime uaTimeOfIso(const std::string& s) {
    UA_DateTimeStruct t = {};   // 20261020 ZJH 拆开的各字段
    int nY = 0, nMo = 0, nD = 0, nH = 0, nMi = 0, nS = 0, nMs = 0;   // 20261020 ZJH 年月日时分秒毫秒
    if (sscanf_s(s.c_str(), "%4d-%2d-%2dT%2d:%2d:%2d.%3dZ", &nY, &nMo, &nD, &nH, &nMi, &nS, &nMs) < 6) return 0;   // 20261020 ZJH 至少要到秒（只有整数，sscanf_s 不要长度参数）
    t.year = static_cast<UA_Int16>(nY);  // 20261031 ZJH 年
    t.month = static_cast<UA_UInt16>(nMo);  // 20261031 ZJH 月
    t.day = static_cast<UA_UInt16>(nD);     // 20261031 ZJH 日
    t.hour = static_cast<UA_UInt16>(nH);    // 20261031 ZJH 时
    t.min = static_cast<UA_UInt16>(nMi);    // 20261031 ZJH 分
    t.sec = static_cast<UA_UInt16>(nS);     // 20261031 ZJH 秒
    t.milliSec = static_cast<UA_UInt16>(nMs);  // 20261031 ZJH 毫秒（串里没有时为 0）
    return UA_DateTime_fromStruct(t);   // 20261020 ZJH 交回
}

// 20261020 ZJH 内建类型 → open62541 的类型描述
inline const UA_DataType* uaDataTypeOf(UaType e) {
    switch (e) {   // 20261020 ZJH 按类型
        case UaType::Boolean: return &UA_TYPES[UA_TYPES_BOOLEAN];  // 20261031 ZJH 布尔
        case UaType::Int16: return &UA_TYPES[UA_TYPES_INT16];      // 20261031 ZJH 16 位整数
        case UaType::Int32: return &UA_TYPES[UA_TYPES_INT32];      // 20261031 ZJH 32 位整数
        case UaType::Float: return &UA_TYPES[UA_TYPES_FLOAT];      // 20261031 ZJH 单精度浮点
        case UaType::String: return &UA_TYPES[UA_TYPES_STRING];    // 20261031 ZJH 字符串
    }
    return &UA_TYPES[UA_TYPES_STRING];   // 20261020 ZJH 兜底
}

// 20261020 ZJH 一个 JSON 标量按 OPC UA 类型写进 Variant（拷贝；类型对不上 = 空 Variant）
inline void setScalarOf(UA_Variant* pOut, UaType e, const kit::JsonValue& v) {
    UA_Variant_init(pOut);   // 20261020 ZJH 先空
    switch (e) {   // 20261020 ZJH 按类型
        case UaType::Boolean: {        // 20261031 ZJH 布尔
            if (!v.isBool()) return;   // 20261020 ZJH 不是布尔：空
            const UA_Boolean b = v.toBool();  // 20261031 ZJH 取布尔值
            UA_Variant_setScalarCopy(pOut, &b, &UA_TYPES[UA_TYPES_BOOLEAN]);  // 20261031 ZJH 拷进 Variant
            return;                      // 20261031 ZJH 写完
        }
        case UaType::Int16: {            // 20261031 ZJH 16 位整数
            if (!v.isNumber()) return;   // 20261020 ZJH 不是数：空
            const UA_Int16 n = static_cast<UA_Int16>(v.toInt(0));  // 20261031 ZJH 取整数（带小数的得 0），截成 16 位
            UA_Variant_setScalarCopy(pOut, &n, &UA_TYPES[UA_TYPES_INT16]);  // 20261031 ZJH 拷进 Variant
            return;                      // 20261031 ZJH 写完
        }
        case UaType::Int32: {            // 20261031 ZJH 32 位整数
            if (!v.isNumber()) return;   // 20261031 ZJH 不是数：空
            const UA_Int32 n = static_cast<UA_Int32>(v.toInt(0));  // 20261031 ZJH 取整数（带小数的得 0），截成 32 位
            UA_Variant_setScalarCopy(pOut, &n, &UA_TYPES[UA_TYPES_INT32]);  // 20261031 ZJH 拷进 Variant
            return;                      // 20261031 ZJH 写完
        }
        case UaType::Float: {            // 20261031 ZJH 单精度浮点
            if (!v.isNumber()) return;   // 20261031 ZJH 不是数：空
            const UA_Float f = static_cast<UA_Float>(v.toDouble(0.0));  // 20261031 ZJH 取浮点，转成单精度
            UA_Variant_setScalarCopy(pOut, &f, &UA_TYPES[UA_TYPES_FLOAT]);  // 20261031 ZJH 拷进 Variant
            return;                      // 20261031 ZJH 写完
        }
        case UaType::String: {           // 20261031 ZJH 字符串
            const std::string s = v.isString() ? v.toStr() : valueText(v);   // 20261020 ZJH 串原样；别的写成文字
            UA_String str = uaView(s);   // 20261031 ZJH 不拷贝的视图，下一行再深拷
            UA_Variant_setScalarCopy(pOut, &str, &UA_TYPES[UA_TYPES_STRING]);  // 20261031 ZJH 拷进 Variant
            return;                      // 20261031 ZJH 写完
        }
    }
}

// 20261020 ZJH 一个结果值 → Variant（多值 = 该类型的数组；无效 = 空 Variant）
inline void setValueOf(UA_Variant* pOut, const ResultValue& rv) {
    UA_Variant_init(pOut);   // 20261020 ZJH 先空
    if (!rv.bValid) return;  // 20261020 ZJH 无效：空
    if (!rv.bMulti) { setScalarOf(pOut, rv.eType, rv.value); return; }   // 20261020 ZJH 单值
    const UA_DataType* pType = uaDataTypeOf(rv.eType);   // 20261020 ZJH 元素类型
    const std::size_t n = rv.value.size();               // 20261020 ZJH 个数
    void* pArr = UA_Array_new(n, pType);                 // 20261020 ZJH 新数组（每个元素已初始化）
    if (!pArr && n > 0) return;   // 20261020 ZJH 分配失败：空
    for (std::size_t i = 0; i < n; ++i) {   // 20261020 ZJH 逐个元素
        UA_Variant one;   // 20261020 ZJH 一个元素先按标量转
        setScalarOf(&one, rv.eType, rv.value.at(i));  // 20261031 ZJH 按元素类型转成标量
        if (!UA_Variant_isEmpty(&one)) UA_copy(one.data, static_cast<char*>(pArr) + i * pType->memSize, pType);   // 20261020 ZJH 拷进数组
        UA_Variant_clear(&one);                  // 20261031 ZJH 释放临时标量
    }
    UA_Variant_setArray(pOut, pArr, n, pType);   // 20261020 ZJH 数组交给 Variant（之后随 Variant 释放）
}

// ===========================================================================
// 20261020 ZJH 建节点（失败照样往下建：一个节点建不了不该让整棵树起不来；返回码给调用方记日志）
// ===========================================================================
// 20261020 ZJH 对象（HasComponent / Organizes 挂在父节点下）
inline UA_StatusCode addObject(UA_Server* pS, const std::string& strId, const std::string& strParent, UA_UInt16 nNs, const std::string& strBrowse,
                               const std::string& strDisplay, bool bFolder = false, UA_UInt32 nParentNs0 = 0) {
    UA_ObjectAttributes a = UA_ObjectAttributes_default;   // 20261020 ZJH 缺省属性
    a.displayName = ltext(strDisplay);                     // 20261020 ZJH 显示名
    const UA_NodeId parent = nParentNs0 ? UA_NODEID_NUMERIC(0, nParentNs0) : sid(strParent);   // 20261020 ZJH 父节点（ns0 号或 ns1 串）
    const UA_NodeId ref = UA_NODEID_NUMERIC(0, bFolder || nParentNs0 ? UA_NS0ID_ORGANIZES : UA_NS0ID_HASCOMPONENT);   // 20261020 ZJH 文件夹用 Organizes
    // 20261031 ZJH 建对象节点，类型为文件夹或基础对象
    return UA_Server_addObjectNode(pS, sid(strId), parent, ref, qn(nNs, strBrowse),
                                   UA_NODEID_NUMERIC(0, bFolder ? UA_NS0ID_FOLDERTYPE : UA_NS0ID_BASEOBJECTTYPE), a, nullptr, nullptr);
}

// 20261020 ZJH 变量（只读；初值 vInit 可为空 Variant；nValueRank -1 = 标量、1 = 一维数组）
inline UA_StatusCode addVariable(UA_Server* pS, const std::string& strId, const std::string& strParent, UA_UInt16 nNs, const std::string& strBrowse,
                                 const std::string& strDisplay, const UA_DataType* pType, const UA_Variant& vInit, UA_Int32 nValueRank = UA_VALUERANK_SCALAR) {
    UA_VariableAttributes a = UA_VariableAttributes_default;   // 20261020 ZJH 缺省属性
    a.displayName = ltext(strDisplay);                         // 20261020 ZJH 显示名
    a.dataType = pType->typeId;                                // 20261020 ZJH 数据类型
    a.valueRank = nValueRank;                                  // 20261020 ZJH 标量 / 数组
    UA_UInt32 nDimUnknown = 0;                                 // 20261020 ZJH 一维数组：长度不定
    if (nValueRank == UA_VALUERANK_ONE_DIMENSION) {            // 20261020 ZJH 一维数组要声明维数（不声明时空数组初值过不了库的类型检查：BadTypeMismatch）
        a.arrayDimensionsSize = 1;  // 20261031 ZJH 一维
        a.arrayDimensions = &nDimUnknown;                      // 20261031 ZJH 维长 0 表示不定长
    }
    a.accessLevel = UA_ACCESSLEVELMASK_READ;                   // 20261020 ZJH 只读（值由插件写）
    a.userAccessLevel = UA_ACCESSLEVELMASK_READ;               // 20261031 ZJH 用户访问级别也只读
    a.value = vInit;                                           // 20261020 ZJH 初值（服务器拷贝）
    return UA_Server_addVariableNode(pS, sid(strId), sid(strParent), UA_NODEID_NUMERIC(0, UA_NS0ID_HASCOMPONENT), qn(nNs, strBrowse),  // 20261031 ZJH 建变量节点，挂在父节点的 HasComponent 下
                                     UA_NODEID_NUMERIC(0, UA_NS0ID_BASEDATAVARIABLETYPE), a, nullptr, nullptr);
}

// 20261020 ZJH 字符串变量
inline UA_StatusCode addStringVar(UA_Server* pS, const std::string& strId, const std::string& strParent, UA_UInt16 nNs, const std::string& strName, const std::string& strValue) {
    UA_String s = uaView(strValue);   // 20261020 ZJH 初值
    UA_Variant v;                     // 20261031 ZJH 初值 Variant
    UA_Variant_setScalar(&v, &s, &UA_TYPES[UA_TYPES_STRING]);  // 20261031 ZJH 只引用不拷贝，建节点时服务器深拷
    return addVariable(pS, strId, strParent, nNs, strName, strName, &UA_TYPES[UA_TYPES_STRING], v);  // 20261031 ZJH 显示名同浏览名
}

// 20261020 ZJH 布尔变量
inline UA_StatusCode addBoolVar(UA_Server* pS, const std::string& strId, const std::string& strParent, UA_UInt16 nNs, const std::string& strName, bool bValue) {
    UA_Boolean b = bValue;   // 20261020 ZJH 初值
    UA_Variant v;            // 20261031 ZJH 初值 Variant
    UA_Variant_setScalar(&v, &b, &UA_TYPES[UA_TYPES_BOOLEAN]);  // 20261031 ZJH 只引用不拷贝，建节点时服务器深拷
    return addVariable(pS, strId, strParent, nNs, strName, strName, &UA_TYPES[UA_TYPES_BOOLEAN], v);  // 20261031 ZJH 显示名同浏览名
}

// 20261020 ZJH 无符号整数变量
inline UA_StatusCode addUInt32Var(UA_Server* pS, const std::string& strId, const std::string& strParent, UA_UInt16 nNs, const std::string& strName, UA_UInt32 nValue) {
    UA_Variant v;   // 20261020 ZJH 初值
    UA_Variant_setScalar(&v, &nValue, &UA_TYPES[UA_TYPES_UINT32]);  // 20261031 ZJH 只引用不拷贝，建节点时服务器深拷
    return addVariable(pS, strId, strParent, nNs, strName, strName, &UA_TYPES[UA_TYPES_UINT32], v);  // 20261031 ZJH 显示名同浏览名
}

// 20261020 ZJH LocalizedText 变量（状态机的 CurrentState / LastTransition）
inline UA_StatusCode addTextVar(UA_Server* pS, const std::string& strId, const std::string& strParent, UA_UInt16 nNs, const std::string& strName, const std::string& strValue) {
    UA_LocalizedText t = ltext(strValue);   // 20261020 ZJH 初值
    UA_Variant v;  // 20261031 ZJH 初值 Variant
    UA_Variant_setScalar(&v, &t, &UA_TYPES[UA_TYPES_LOCALIZEDTEXT]);  // 20261031 ZJH 只引用不拷贝，建节点时服务器深拷
    return addVariable(pS, strId, strParent, nNs, strName, strName, &UA_TYPES[UA_TYPES_LOCALIZEDTEXT], v);  // 20261031 ZJH 显示名同浏览名
}

// 20261020 ZJH 写一个变量的值（拷贝）
inline UA_StatusCode writeVar(UA_Server* pS, const std::string& strId, const UA_Variant& v) { return UA_Server_writeValue(pS, sid(strId), v); }

// 20261020 ZJH 写字符串
inline UA_StatusCode writeString(UA_Server* pS, const std::string& strId, const std::string& strValue) {
    UA_String s = uaView(strValue);   // 20261020 ZJH 值
    UA_Variant v;                     // 20261031 ZJH 值 Variant
    UA_Variant_setScalar(&v, &s, &UA_TYPES[UA_TYPES_STRING]);  // 20261031 ZJH 只引用不拷贝，写值时服务器深拷
    return writeVar(pS, strId, v);    // 20261031 ZJH 写进变量
}

// 20261020 ZJH 写布尔
inline UA_StatusCode writeBool(UA_Server* pS, const std::string& strId, bool bValue) {
    UA_Boolean b = bValue;   // 20261020 ZJH 值
    UA_Variant v;            // 20261031 ZJH 值 Variant
    UA_Variant_setScalar(&v, &b, &UA_TYPES[UA_TYPES_BOOLEAN]);  // 20261031 ZJH 只引用不拷贝，写值时服务器深拷
    return writeVar(pS, strId, v);  // 20261031 ZJH 写进变量
}

// 20261020 ZJH 写无符号整数
inline UA_StatusCode writeUInt32(UA_Server* pS, const std::string& strId, UA_UInt32 nValue) {
    UA_Variant v;   // 20261020 ZJH 值
    UA_Variant_setScalar(&v, &nValue, &UA_TYPES[UA_TYPES_UINT32]);  // 20261031 ZJH 只引用不拷贝，写值时服务器深拷
    return writeVar(pS, strId, v);  // 20261031 ZJH 写进变量
}

// 20261020 ZJH 写 LocalizedText；bActive 假时状态码写 BadStateNotActive（子状态机不活动，同 MERLIC）
inline UA_StatusCode writeText(UA_Server* pS, const std::string& strId, const std::string& strValue, bool bActive = true) {
    UA_LocalizedText t = ltext(strValue);   // 20261020 ZJH 值
    UA_DataValue dv;                        // 20261031 ZJH 带状态码的值
    UA_DataValue_init(&dv);                 // 20261031 ZJH 清成空值
    if (bActive) {   // 20261020 ZJH 活动：有值、Good
        UA_Variant_setScalar(&dv.value, &t, &UA_TYPES[UA_TYPES_LOCALIZEDTEXT]);  // 20261031 ZJH 只引用不拷贝
        dv.hasValue = true;                 // 20261031 ZJH 标记带值
    } else {   // 20261020 ZJH 不活动：没值、BadStateNotActive
        dv.hasStatus = true;                // 20261031 ZJH 标记带状态码
        dv.status = UA_STATUSCODE_BADSTATENOTACTIVE;  // 20261031 ZJH 子状态机不活动
    }
    return UA_Server_writeDataValue(pS, sid(strId), dv);  // 20261031 ZJH 写进变量（值与状态码一起）
}

// 20261020 ZJH 写字符串数组（SystemInfo.PreparedRecipeIds）
inline UA_StatusCode writeStringArray(UA_Server* pS, const std::string& strId, const std::vector<std::string>& vec) {
    std::vector<UA_String> arr;   // 20261020 ZJH 视图数组（指向 vec 里的串）
    arr.reserve(vec.size());      // 20261031 ZJH 预留空间
    for (const std::string& s : vec) arr.push_back(uaView(s));  // 20261031 ZJH 每个串做一个视图
    UA_Variant v;                 // 20261031 ZJH 值 Variant
    UA_Variant_setArray(&v, arr.empty() ? UA_EMPTY_ARRAY_SENTINEL : arr.data(), arr.size(), &UA_TYPES[UA_TYPES_STRING]);   // 20261020 ZJH 空数组也是数组（不是 null）
    return writeVar(pS, strId, v);  // 20261031 ZJH 写进变量
}

// 20261020 ZJH 方法的一个参数描述
struct ArgSpec {
    std::string        strName;   // 20261020 ZJH 名字
    const UA_DataType* pType;     // 20261020 ZJH 类型（BaseDataType 用 nullptr）
    UA_Int32           nValueRank = UA_VALUERANK_SCALAR;   // 20261020 ZJH 标量 / 数组 / 任意
    std::string        strDesc;   // 20261020 ZJH 说明
};

// 20261020 ZJH 方法（异步：调用进服务器队列，插件线程取出来做，取舍 G-e）。占位回调永远不该被调到
inline UA_StatusCode asyncPlaceholder(UA_Server*, const UA_NodeId*, void*, const UA_NodeId*, void*, const UA_NodeId*, void*, size_t, const UA_Variant*, size_t, UA_Variant*) {
    return UA_STATUSCODE_BADINTERNALERROR;   // 20261020 ZJH 异步方法不走回调
}
// 20261031 ZJH 建一个异步方法节点，入参出参按描述生成
inline UA_StatusCode addMethod(UA_Server* pS, const std::string& strId, const std::string& strParent, UA_UInt16 nNs, const std::string& strName,
                               const std::vector<ArgSpec>& vecIn, const std::vector<ArgSpec>& vecOut, const std::string& strDesc = std::string()) {
    UA_MethodAttributes a = UA_MethodAttributes_default;   // 20261020 ZJH 缺省属性
    a.displayName = ltext(strName);                        // 20261020 ZJH 显示名
    a.description = ltext(strDesc);                        // 20261020 ZJH 说明
    a.executable = true;                                   // 20261020 ZJH 可执行
    a.userExecutable = true;            // 20261031 ZJH 当前用户也可执行
    // 20261020 ZJH 参数描述（视图；服务器拷贝）
    auto toArgs = [](const std::vector<ArgSpec>& vec) {
        std::vector<UA_Argument> out;   // 20261020 ZJH 结果
        for (const ArgSpec& s : vec) {  // 20261031 ZJH 逐个参数
            UA_Argument arg;            // 20261031 ZJH 一个参数描述
            UA_Argument_init(&arg);     // 20261031 ZJH 先清成缺省
            arg.name = uaView(s.strName);  // 20261031 ZJH 参数名
            arg.dataType = s.pType ? s.pType->typeId : UA_NODEID_NUMERIC(0, UA_NS0ID_BASEDATATYPE);   // 20261020 ZJH 没给类型 = BaseDataType（Variant）
            arg.valueRank = s.nValueRank;  // 20261031 ZJH 标量或数组
            arg.description = ltext(s.strDesc);  // 20261031 ZJH 参数说明
            out.push_back(arg);                  // 20261031 ZJH 加入结果
        }
        return out;  // 20261031 ZJH 交回参数描述数组
    };
    const std::vector<UA_Argument> vIn = toArgs(vecIn);     // 20261020 ZJH 入参
    const std::vector<UA_Argument> vOut = toArgs(vecOut);   // 20261020 ZJH 出参
    // 20261031 ZJH 建方法节点，回调是占位，真正处理走异步队列
    const UA_StatusCode rc = UA_Server_addMethodNode(pS, sid(strId), sid(strParent), UA_NODEID_NUMERIC(0, UA_NS0ID_HASCOMPONENT), qn(nNs, strName), a,
                                                     asyncPlaceholder, vIn.size(), vIn.empty() ? nullptr : vIn.data(), vOut.size(), vOut.empty() ? nullptr : vOut.data(),
                                                     nullptr, nullptr);
    if (rc != UA_STATUSCODE_GOOD) return rc;   // 20261020 ZJH 建不了
    return UA_Server_setMethodNodeAsync(pS, sid(strId), true);   // 20261020 ZJH 标成异步
}

// 20261020 ZJH 删一个节点（连同子节点与指向它的引用）；不存在不算错
inline void removeNode(UA_Server* pS, const std::string& strId) { UA_Server_deleteNode(pS, sid(strId), true); }

}   // namespace quartz::opcua
