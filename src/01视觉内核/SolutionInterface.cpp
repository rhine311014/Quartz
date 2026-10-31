// 20261015 ZJH Q13c-T1：方案接口——开放参数与结果（见头文件）
#include "SolutionInterface.h"

#include "NodeRefs.h"   // 20261015 ZJH Q13c-T4：引用槽（引用别的工具的参数不能开放）
#include "Solution.h"
#include "ToolRegistry.h"
#include "abi/FieldDesc.h"
#include "abi/ParamSpec.h"

#include <QCoreApplication>   // 20261015 ZJH 给人看的原因要翻译
#include <QJsonObject>
#include <QMetaType>
#include <QSet>

#include <algorithm>  // 20261019 ZJH Q14e：std::clamp / std::min（多值转换）
#include <cfloat>    // 20261015 ZJH FLT_MAX（REAL 的范围）
#include <cmath>     // 20261015 ZJH std::llround、std::isfinite
#include <cstdint>   // 20261015 ZJH INT32_MIN / INT32_MAX

namespace quartz::vision {  // 20261015 ZJH 视觉内核命名空间

namespace {
// 20261015 ZJH JSON 键（一项开放）
const QString& keyKind() { static const QString s = QStringLiteral("kind"); return s; }   // 20261015 ZJH 种类
const QString& keyRef() { static const QString s = QStringLiteral("ref"); return s; }     // 20261015 ZJH 引用
const QString& keyName() { static const QString s = QStringLiteral("name"); return s; }   // 20261015 ZJH 名字
const QString& keyType() { static const QString s = QStringLiteral("type"); return s; }   // 20261015 ZJH 类型
const QString& keySlot() { static const QString s = QStringLiteral("slot"); return s; }   // 20261015 ZJH 位号

// 20261015 ZJH 本机工位（远程工位的结果到主机只有判定、参数主机也改不了：不能开放，R5）
bool isLocalStation(const StationDef& def) { return def.strExecutor == QStringLiteral("local"); }

// 20261015 ZJH QMetaType 是不是整数
bool isIntegerMeta(int nType) {
    switch (nType) {   // 20261015 ZJH 各整数类型
        case QMetaType::Int:  // 20261015 ZJH 32 位有符号
        case QMetaType::UInt:  // 20261015 ZJH 32 位无符号
        case QMetaType::LongLong:  // 20261015 ZJH 64 位有符号（qint64）
        case QMetaType::ULongLong:  // 20261015 ZJH 64 位无符号
        case QMetaType::Short:  // 20261015 ZJH 16 位有符号
        case QMetaType::UShort:  // 20261015 ZJH 16 位无符号
        case QMetaType::Long:  // 20261015 ZJH long（Windows 上 32 位）
        case QMetaType::ULong: return true;   // 20261015 ZJH 是
        default: return false;                 // 20261015 ZJH 不是
    }
}

// 20261015 ZJH QMetaType 是不是浮点
bool isFloatMeta(int nType) { return nType == QMetaType::Double || nType == QMetaType::Float; }

// 20261015 ZJH Q13c-T4：这个参数是不是引用槽（NodeRefs 登记的输入图、点名、规则字段、发送模板……）——改它等于改连线，不交给外部
bool isRefSlot(const QString& strType, const QString& strKey) {
    for (const NodeRefSlot& s : nodeRefSlots()) {   // 20261015 ZJH 逐个登记的槽
        if ((s.strType.isEmpty() || s.strType == strType) && s.strKey == strKey) return true;   // 20261015 ZJH 类型为空 = 所有类型都有（输入图键）
    }
    return false;   // 20261015 ZJH 不是引用槽
}

// 20261015 ZJH 按标量的 QMetaType 给类型（第一个是缺省）；不能开放返回空
QVector<ExposeType> typesForMeta(int nType) {
    if (nType == QMetaType::Bool) return {ExposeType::Bool};                       // 20261015 ZJH 布尔
    if (isIntegerMeta(nType)) return {ExposeType::DInt, ExposeType::Int};          // 20261015 ZJH 整数：缺省 DINT，可改 INT
    if (isFloatMeta(nType)) return {ExposeType::Real};                              // 20261015 ZJH 浮点
    if (nType == QMetaType::QString) return {ExposeType::String};                   // 20261015 ZJH 文字
    return {};                                                                      // 20261015 ZJH 别的（图像、区域、句柄）：不能开放
}
}   // namespace

// 20261015 ZJH 种类 → JSON 里的写法（param / result）
QString exposeKindName(ExposeKind eKind) {
    return eKind == ExposeKind::Param ? QStringLiteral("param") : QStringLiteral("result");   // 20261015 ZJH JSON 写法
}

// 20261015 ZJH JSON 里的写法 → 种类；认不得返回假、出参不动
bool exposeKindFromName(const QString& strName, ExposeKind* pKind) {
    if (strName == QStringLiteral("param")) { if (pKind) *pKind = ExposeKind::Param; return true; }     // 20261015 ZJH 参数
    if (strName == QStringLiteral("result")) { if (pKind) *pKind = ExposeKind::Result; return true; }   // 20261015 ZJH 结果
    return false;   // 20261015 ZJH 认不得
}

// 20261015 ZJH 类型 → PLC 文档里的写法（大写，同 IEC 61131-3 基本类型名）
QString exposeTypeName(ExposeType eType) {
    switch (eType) {   // 20261015 ZJH 逐个类型
        case ExposeType::Bool:   return QStringLiteral("BOOL");  // 20261015 ZJH 布尔
        case ExposeType::Int:    return QStringLiteral("INT");  // 20261015 ZJH 16 位整数
        case ExposeType::DInt:   return QStringLiteral("DINT");  // 20261015 ZJH 32 位整数
        case ExposeType::Real:   return QStringLiteral("REAL");  // 20261015 ZJH 32 位浮点
        case ExposeType::String: return QStringLiteral("STRING");  // 20261015 ZJH 定长文字
    }
    return QStringLiteral("REAL");   // 20261015 ZJH 兜底（越界整数）
}

// 20261015 ZJH 写法 → 类型（不分大小写、去首尾空白）；认不得返回假、出参不动
bool exposeTypeFromName(const QString& strName, ExposeType* pType) {
    const QString strUp = strName.trimmed().toUpper();   // 20261015 ZJH 不分大小写
    ExposeType e = ExposeType::Real;                      // 20261015 ZJH 认出来的类型
    if (strUp == QStringLiteral("BOOL")) e = ExposeType::Bool;  // 20261015 ZJH 布尔
    else if (strUp == QStringLiteral("INT")) e = ExposeType::Int;  // 20261015 ZJH 16 位整数
    else if (strUp == QStringLiteral("DINT")) e = ExposeType::DInt;  // 20261015 ZJH 32 位整数
    else if (strUp == QStringLiteral("REAL")) e = ExposeType::Real;  // 20261015 ZJH 32 位浮点
    else if (strUp == QStringLiteral("STRING")) e = ExposeType::String;  // 20261015 ZJH 文字
    else return false;   // 20261015 ZJH 认不得
    if (pType) *pType = e;   // 20261015 ZJH 交回
    return true;  // 20261015 ZJH 认出来了
}

namespace {
// 20261015 ZJH Q13c 评审 A-M1：解析一项（readNodeExposes 与「找出读不了的项」共用一个判据，两边不会走岔）；读不了返回假
bool parseExposeObject(const QJsonObject& o, ExposeItem* pItem) {
    ExposeItem item;                              // 20261015 ZJH 解析结果
    item.strRef = o.value(keyRef()).toString().trimmed();  // 20261015 ZJH 引用：去首尾空白
    item.strName = o.value(keyName()).toString().trimmed();  // 20261015 ZJH 名字：去首尾空白
    item.nSlot = o.value(keySlot()).toInt(-1);  // 20261015 ZJH 位号：缺失或不是数时给 -1，下面当坏项
    const bool bKind = exposeKindFromName(o.value(keyKind()).toString(), &item.eKind);   // 20261015 ZJH 种类认得吗
    const bool bType = exposeTypeFromName(o.value(keyType()).toString(), &item.eType);   // 20261015 ZJH 类型认得吗（以后版本加的 LREAL 这里认不得）
    if (!bKind || !bType || item.strRef.isEmpty() || item.strName.isEmpty() || item.nSlot < 0) return false;   // 20261015 ZJH 坏项 / 新版本的项
    item.objRaw = o;   // 20261015 ZJH 原文留着：写回时本版本不认识的键原样保留
    *pItem = item;     // 20261015 ZJH 交回解析结果
    return true;       // 20261015 ZJH 读得了
}
}   // namespace

// 20261015 ZJH 读一个节点附加键里的开放项；坏项跳过并往 pWarn 记一句（pWarn 可空）
QVector<ExposeItem> readNodeExposes(const FlowNode& node, QStringList* pWarn) {
    QVector<ExposeItem> vec;   // 20261015 ZJH 读出来的
    const QJsonArray arr = node.extra.value(QLatin1String(kExposeKey)).toArray();   // 20261015 ZJH 没有这个键 = 空数组
    for (int i = 0; i < arr.size(); ++i) {   // 20261015 ZJH 逐项
        ExposeItem item;   // 20261015 ZJH 解析结果
        if (!parseExposeObject(arr.at(i).toObject(), &item)) {   // 20261015 ZJH 坏项：跳过并说一声（写回时原样留着，见 writeNodeExposes）
            // 20261015 ZJH Q13c 评审 A-M4：一次多参数 arg（节点名里带「%2」也不会被后一个 arg 替换）
            if (pWarn) *pWarn << QCoreApplication::translate("SolutionInterface", "节点 %1 的第 %2 个开放项读不了（种类、类型、引用、名字或位号不对，或是新版本写的），跳过").arg(node.strName, QString::number(i + 1));  // 20261015 ZJH 序号从 1 数，给人看
            continue;  // 20261015 ZJH 不让一项坏的拖垮整个节点
        }
        item.strNode = node.strName;   // 20261015 ZJH 顺手填上节点
        vec.push_back(item);  // 20261015 ZJH 收下好的一项
    }
    return vec;   // 20261015 ZJH 交回
}

// 20261015 ZJH 一组开放项 → JSON 数组（节点附加键的写法；也用来比两组是否相同）
QJsonArray exposesToJson(const QVector<ExposeItem>& vecItems) {
    QJsonArray arr;   // 20261015 ZJH 写出来的
    for (const ExposeItem& item : vecItems) {   // 20261015 ZJH 逐项（工位、节点不写：它们就是挂在哪个节点上）
        QJsonObject o = item.objRaw;  // 20261015 ZJH Q13c 评审 A-M1：以读进来时的原文为底（本版本不认识的键原样保留），再盖上认得的五个键
        o.insert(keyKind(), exposeKindName(item.eKind));  // 20261015 ZJH 种类
        o.insert(keyRef(), item.strRef);  // 20261015 ZJH 引用
        o.insert(keyName(), item.strName);  // 20261015 ZJH 名字
        o.insert(keyType(), exposeTypeName(item.eType));  // 20261015 ZJH 类型（写大写名，文件里人能看懂）
        o.insert(keySlot(), item.nSlot);  // 20261015 ZJH 位号
        arr.push_back(o);  // 20261015 ZJH 按原顺序追加（顺序就是界面列的顺序）
    }
    return arr;   // 20261015 ZJH 交回
}

// 20261015 ZJH 把一组开放项写进节点附加键；节点上原有的、读不了的项原样留在末尾（A-M1）；什么都不剩就删键
void writeNodeExposes(FlowNode& node, const QVector<ExposeItem>& vecItems) {
    QJsonArray arr = exposesToJson(vecItems);   // 20261015 ZJH 认得的这一组
    const QJsonArray arrOld = node.extra.value(QLatin1String(kExposeKey)).toArray();   // 20261015 ZJH 节点上原来的数组
    for (const QJsonValue& v : arrOld) {   // 20261015 ZJH Q13c 评审 A-M1：原来读不了的项（以后版本加的类型、手改坏的）原样留着，不随这次改动丢
        ExposeItem dummy;   // 20261015 ZJH 只为判读得了读不了
        if (!parseExposeObject(v.toObject(), &dummy)) arr.push_back(v);  // 20261015 ZJH 读不了的原样追加到末尾（读得了的已由 vecItems 代表）
    }
    if (arr.isEmpty()) node.extra.remove(QLatin1String(kExposeKey));             // 20261015 ZJH 空：删键（没开放过的节点逐字节不变）
    else node.extra.insert(QLatin1String(kExposeKey), arr);                      // 20261015 ZJH 写数组
}

// 20261021 ZJH Q17-P1：读节点上存的工具面板附加页签（键不在 / 不是对象 = 两张空表；数组里不是字符串的项跳过）
void readNodeWsTabs(const FlowNode& node, QStringList* pParams, QStringList* pResults) {
    const QJsonObject o = node.extra.value(QLatin1String(kWsTabsKey)).toObject();   // 20261021 ZJH 没有这个键 = 空对象
    auto fnList = [&o](const char* szKey) {   // 20261021 ZJH 取一个数组里的字符串项
        QStringList lst;
        for (const QJsonValue& v : o.value(QLatin1String(szKey)).toArray()) {
            if (v.isString() && !v.toString().isEmpty() && !lst.contains(v.toString())) lst << v.toString();   // 20261021 ZJH 去空、去重
        }
        return lst;
    };
    if (pParams) *pParams = fnList("params");     // 20261021 ZJH 参数页签的键
    if (pResults) *pResults = fnList("results");  // 20261021 ZJH 结果页签的字段
}

// 20261021 ZJH Q17-P1：写回（去重保序）；两组都空就删键——没加过页签的节点逐字节不变
void writeNodeWsTabs(FlowNode& node, const QStringList& lstParams, const QStringList& lstResults) {
    auto fnArr = [](const QStringList& lst) {   // 20261021 ZJH 去空去重后的数组
        QJsonArray arr;
        QStringList lstSeen;
        for (const QString& s : lst) {
            if (s.isEmpty() || lstSeen.contains(s)) continue;
            lstSeen << s;
            arr.push_back(s);
        }
        return arr;
    };
    const QJsonArray arrP = fnArr(lstParams), arrR = fnArr(lstResults);
    if (arrP.isEmpty() && arrR.isEmpty()) {   // 20261021 ZJH 两组都空：删键
        node.extra.remove(QLatin1String(kWsTabsKey));
        return;
    }
    QJsonObject o;   // 20261021 ZJH 只写非空的那组
    if (!arrP.isEmpty()) o.insert(QStringLiteral("params"), arrP);
    if (!arrR.isEmpty()) o.insert(QStringLiteral("results"), arrR);
    node.extra.insert(QLatin1String(kWsTabsKey), o);
}

// 20261015 ZJH Q13c 评审 B-I4：换流程丢掉的开放项（按名字不分大小写比：删节点带走的；改名的节点附加键跟着走，名字还在）
QVector<ExposeItem> exposesLostBy(const Flow& before, const Flow& after) {
    QSet<QString> setAfter;   // 20261015 ZJH 换后还在的名字
    for (const FlowNode& node : after.nodes) {  // 20261015 ZJH 换后的逐个节点
        for (const ExposeItem& item : readNodeExposes(node)) setAfter.insert(item.strName.toCaseFolded());  // 20261015 ZJH 名字折叠大小写后收进集合（名字不分大小写）
    }
    QVector<ExposeItem> vecLost;   // 20261015 ZJH 丢掉的
    for (const FlowNode& node : before.nodes) {   // 20261015 ZJH 换前的逐个节点
        for (const ExposeItem& item : readNodeExposes(node)) {  // 20261015 ZJH 节点上的每一项
            if (!setAfter.contains(item.strName.toCaseFolded())) vecLost.push_back(item);   // 20261015 ZJH 换后找不到这个名字
        }
    }
    return vecLost;   // 20261015 ZJH 交回
}

// 20261015 ZJH Q13c 评审 A-M1：全方案读不了的开放项数（页面提示用）
int countUnreadableExposes(const Solution& sol) {
    int n = 0;   // 20261015 ZJH 计数
    for (const StationDef& def : sol.stations) {   // 20261015 ZJH 逐工位
        for (const FlowNode& node : def.flow.nodes) {   // 20261015 ZJH 逐节点
            for (const QJsonValue& v : node.extra.value(QLatin1String(kExposeKey)).toArray()) {   // 20261015 ZJH 逐项
                ExposeItem dummy;   // 20261015 ZJH 只为判读得了读不了
                if (!parseExposeObject(v.toObject(), &dummy)) ++n;  // 20261015 ZJH 解析失败的才计数
            }
        }
    }
    return n;   // 20261015 ZJH 交回
}

// 20261015 ZJH 收齐全方案的开放项（带工位与节点），顺序 = 工位顺序 × 节点顺序 × 节点内顺序（核对报错与起名都按它）
QVector<ExposeItem> collectExposes(const Solution& sol) {
    QVector<ExposeItem> vec;   // 20261015 ZJH 全方案的
    for (const StationDef& def : sol.stations) {   // 20261015 ZJH 按工位顺序
        for (const FlowNode& node : def.flow.nodes) {   // 20261015 ZJH 按节点顺序
            for (ExposeItem item : readNodeExposes(node)) {   // 20261015 ZJH 节点里的顺序
                item.strStation = def.strName;   // 20261015 ZJH 带上工位
                vec.push_back(item);  // 20261015 ZJH 收进全方案清单
            }
        }
    }
    return vec;   // 20261015 ZJH 交回
}

// 20261015 ZJH 某工位的开放结果清单（运行器每轮按它抄值）；工位不在返回空
QVector<ExposeItem> stationResultExposes(const Solution& sol, const QString& strStation) {
    const StationDef* pDef = sol.station(strStation);   // 20261015 ZJH 这个工位
    if (!pDef) return {};                               // 20261015 ZJH 不在：空
    return flowResultExposes(strStation, pDef->flow);   // 20261015 ZJH 与运行器构造时同一个取法
}

// 20261015 ZJH 从一份流程里取开放结果（运行器构造时用：不经方案，直接按工位定义的流程取）
QVector<ExposeItem> flowResultExposes(const QString& strStation, const Flow& flow, QStringList* pWarn) {
    QVector<ExposeItem> vec;   // 20261015 ZJH 这个工位流程里的开放结果
    for (const FlowNode& node : flow.nodes) {   // 20261015 ZJH 按节点顺序
        for (ExposeItem item : readNodeExposes(node, pWarn)) {   // 20261015 ZJH 节点里的顺序（坏项读的时候已跳过；Q13c 评审 B-I3：原因交给调用方记日志）
            if (item.eKind != ExposeKind::Result) continue;   // 20261015 ZJH 只要结果：参数不抄值
            item.strStation = strStation;   // 20261015 ZJH 带上工位
            vec.push_back(item);  // 20261015 ZJH 收进清单
        }
    }
    return vec;   // 20261015 ZJH 交回
}

// 20261015 ZJH 一组开放项写成审计里的一行文字（改前 / 改后两栏用）
QString exposesAuditText(const QVector<ExposeItem>& vecItems) {
    if (vecItems.isEmpty()) return QStringLiteral("（无）");   // 20261015 ZJH 空组  i18n: skip（审计）
    QStringList lst;   // 20261015 ZJH 逐项
    for (const ExposeItem& item : vecItems) {  // 20261015 ZJH 每项写成「名字（种类 类型#位号 ← 引用）」
        const QString strKind = item.eKind == ExposeKind::Param ? QStringLiteral("参数") : QStringLiteral("结果");   // 20261015 ZJH 种类  i18n: skip（审计）
        // 20261015 ZJH Q13c 评审 A-M4：一次多参数 arg——名字里带「%2」也不会被后一个 arg 替换（审计记错）
        lst << QStringLiteral("%1（%2 %3#%4 ← %5）").arg(item.strName, strKind, exposeTypeName(item.eType), QString::number(item.nSlot), item.strRef);   // 20261015 ZJH 一项  i18n: skip（审计）
    }
    return lst.join(QStringLiteral("；"));   // 20261015 ZJH 用中文分号连  i18n: skip（审计）
}

// 20261015 ZJH 某工具的某个参数 / 结果能开放成哪些 PLC 类型（第一个是缺省；R4 对应表）；不能开放返回空，原因写进 pWhyNot
QVector<ExposeType> exposeTypesFor(ExposeKind eKind, const QString& strToolType, const QString& strRef, const ToolRegistry& registry, QString* pWhyNot) {
    if (eKind == ExposeKind::Param) {   // 20261015 ZJH 参数：按规格
        for (const abi::ParamSpec& spec : registry.paramSpecs(strToolType)) {   // 20261015 ZJH 找这个键
            if (spec.strKey != strRef) continue;  // 20261015 ZJH 不是这个键：看下一条规格
            if (isRefSlot(strToolType, strRef)) {   // 20261015 ZJH Q13c-T4：引用别的工具的参数：改它等于改连线，不能开放
                if (pWhyNot) *pWhyNot = QCoreApplication::translate("SolutionInterface", "引用别的工具的参数不能开放（改它等于改连线）");  // 20261015 ZJH 说原因
                return {};  // 20261015 ZJH 空 = 不能开放
            }
            switch (spec.type) {   // 20261015 ZJH 按参数类型（R4）
                case abi::ParamType::Bool:   return {ExposeType::Bool};  // 20261015 ZJH 布尔 → BOOL
                case abi::ParamType::Int:    return {ExposeType::DInt, ExposeType::Int};  // 20261015 ZJH 整数 → 缺省 DINT，可改 INT
                case abi::ParamType::Double: return {ExposeType::Real};  // 20261015 ZJH 浮点 → REAL
                case abi::ParamType::Text:  // 20261015 ZJH 文字
                case abi::ParamType::File:  // 20261015 ZJH 文件路径
                case abi::ParamType::Folder: return {ExposeType::String};  // 20261015 ZJH 文字、文件、目录 → STRING
                case abi::ParamType::Enum: {  // 20261015 ZJH 枚举：看候选值是什么
                    // 20261015 ZJH 枚举：值全是整数 → 按值（DINT / INT）；有文字值 → 按文字（STRING）
                    bool bAllInt = !spec.lstEnumValue.isEmpty();   // 20261015 ZJH 值是不是全是整数
                    for (const QVariant& v : spec.lstEnumValue) bAllInt = bAllInt && isIntegerMeta(v.metaType().id());  // 20261015 ZJH 有一个不是整数就整体按文字
                    if (bAllInt) return {ExposeType::DInt, ExposeType::Int};  // 20261015 ZJH 全整数：按值开放
                    return {ExposeType::String};  // 20261015 ZJH 有文字值：按文字开放
                }
                case abi::ParamType::Button:  // 20261015 ZJH 按钮：动作不是值
                case abi::ParamType::Roi:  // 20261015 ZJH 区域：PLC 类型装不下
                    if (pWhyNot) *pWhyNot = QCoreApplication::translate("SolutionInterface", "按钮、区域类参数不能开放");  // 20261015 ZJH 说原因
                    return {};  // 20261015 ZJH 不能开放
            }
            return {};   // 20261015 ZJH 兜底（越界整数）
        }
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("SolutionInterface", "算子 %1 没有参数 %2").arg(strToolType, strRef);  // 20261015 ZJH 规格里找不到这个键
        return {};   // 20261015 ZJH 认不得的键
    }
    for (const abi::FieldDesc& field : registry.outputFields(strToolType)) {   // 20261015 ZJH 结果：按算子自描述找字段
        if (field.strName != strRef) continue;  // 20261015 ZJH 不是这个字段：看下一个
        if (field.nType == QMetaType::QVariantList) {   // 20261015 ZJH 列表：按元素类型、取第一个值（同 MERLIC 元组只传首值）
            const QVector<ExposeType> vec = typesForMeta(field.nElemType);   // 20261015 ZJH 元素能开放成什么
            if (vec.isEmpty() && pWhyNot) *pWhyNot = QCoreApplication::translate("SolutionInterface", "检查项、位姿这类列表不能开放（只开放数值、文字列表的第一个值）");  // 20261015 ZJH 元素是复合类型：说原因
            return vec;  // 20261015 ZJH 交回（空 = 不能开放）
        }
        const QVector<ExposeType> vec = typesForMeta(field.nType);   // 20261015 ZJH 标量
        if (vec.isEmpty() && pWhyNot) *pWhyNot = QCoreApplication::translate("SolutionInterface", "图像、区域这类结果不能开放");  // 20261015 ZJH 图像、区域、句柄：说原因
        return vec;  // 20261015 ZJH 交回（空 = 不能开放）
    }
    if (pWhyNot) *pWhyNot = QCoreApplication::translate("SolutionInterface", "算子 %1 没有输出 %2").arg(strToolType, strRef);  // 20261015 ZJH 自描述里找不到这个字段
    return {};   // 20261015 ZJH 认不得的字段
}

namespace {
// 20261015 ZJH Q13c 评审 A-I1：分组问题的组键（撞名 = 不分大小写的名字；撞位 = 种类 | 类型 | 位号；同节点重复引用 = 工位 | 节点 | 种类 | 引用）
QString nameGroupKey(const ExposeItem& item) { return item.strName.toCaseFolded(); }   // 20261015 ZJH 与 QString::compare 不分大小写同口径
QString slotGroupKey(const ExposeItem& item) {  // 20261015 ZJH 撞位号的组键
    return exposeKindName(item.eKind) + QLatin1Char('|') + exposeTypeName(item.eType) + QLatin1Char('|') + QString::number(item.nSlot);   // 20261015 ZJH 同一个 PLC 地址
}
QString refGroupKey(const ExposeItem& item) {  // 20261015 ZJH 重复引用的组键，也是单项问题的身份键
    return item.strStation + QLatin1Char('|') + item.strNode + QLatin1Char('|') + exposeKindName(item.eKind) + QLatin1Char('|') + item.strRef;   // 20261015 ZJH 一项的身份（不含名字）
}
// 20261015 ZJH 这一类是不是分组问题（按组里的项数判新旧）；其余是单项问题（按「类别 | 身份」判新旧）
bool isGroupProblem(ExposeProblemKind e) {
    return e == ExposeProblemKind::DuplicateName || e == ExposeProblemKind::SlotClash || e == ExposeProblemKind::DuplicateRef;   // 20261015 ZJH 三类分组问题
}
// 20261015 ZJH 一组开放项里某个组有几项
int groupSize(const QVector<ExposeItem>& vec, ExposeProblemKind e, const QString& strKey) {
    int n = 0;   // 20261015 ZJH 计数
    for (const ExposeItem& item : vec) {   // 20261015 ZJH 逐项算它的组键
        const QString k = e == ExposeProblemKind::DuplicateName ? nameGroupKey(item) : e == ExposeProblemKind::SlotClash ? slotGroupKey(item) : refGroupKey(item);   // 20261015 ZJH 按类别取键
        if (k == strKey) ++n;   // 20261015 ZJH 同组
    }
    return n;   // 20261015 ZJH 交回
}
}   // namespace

// 20261015 ZJH 核对全方案的开放项：位号越界、撞名、撞位号、同节点重复引用、节点不在、远程工位、锁定参数、引用与类型（给了注册表才核）
// 返回: 问题清单（每条带出问题那项的下标、原因、类别与身份键），按项的顺序；空 = 没问题
QVector<ExposeProblem> checkExposes(const Solution& sol, const QVector<ExposeItem>& vecAll, const ToolRegistry* pRegistry) {
    QVector<ExposeProblem> vec;   // 20261015 ZJH 问题
    // 20261015 ZJH 记一条：Q13c 评审 A-I1 带上类别与身份键（判「新问题」不看原因文字）
    const auto add = [&vec](int nIndex, const QString& strWhy, ExposeProblemKind eKind, const QString& strKey) { vec.push_back(ExposeProblem{nIndex, strWhy, eKind, strKey}); };
    for (int i = 0; i < vecAll.size(); ++i) {   // 20261015 ZJH 逐项
        const ExposeItem& item = vecAll[i];     // 20261015 ZJH 这一项
        const QString strId = refGroupKey(item);   // 20261015 ZJH 这一项的身份（单项问题的键）
        // 20261015 ZJH Q13c 评审 A-Q5：位号 0–kExposeMaxSlot（负数算不出地址；太大把 PLC 地址区撑得很大）
        if (item.nSlot < 0 || item.nSlot > kExposeMaxSlot) {
            add(i, QCoreApplication::translate("SolutionInterface", "「%1」的位号 %2 不在 0–%3 之间").arg(item.strName, QString::number(item.nSlot), QString::number(kExposeMaxSlot)),  // 20261015 ZJH 位号越界（单项问题）
                ExposeProblemKind::SlotRange, strId);   // 20261015 ZJH 说出位号与范围
        }
        // 20261015 ZJH 名字撞（不分大小写）：只在后出现的那一项上报，一处撞名报一条
        for (int j = 0; j < i; ++j) {  // 20261015 ZJH 只和前面的项比，避免同一对撞名报两遍
            if (QString::compare(vecAll[j].strName, item.strName, Qt::CaseInsensitive) == 0) {  // 20261015 ZJH 不分大小写相等 = 撞名
                add(i, QCoreApplication::translate("SolutionInterface", "名字「%1」已经用过了（%2 · %3）").arg(item.strName, vecAll[j].strStation, vecAll[j].strNode),  // 20261015 ZJH 撞名（分组问题，键 = 折叠大小写的名字）
                    ExposeProblemKind::DuplicateName, nameGroupKey(item));  // 20261015 ZJH 说清先用的那项在哪个工位、节点
                break;  // 20261015 ZJH 一项只报一次撞名
            }
        }
        // 20261015 ZJH 同种类同类型位号撞（PLC 地址撞了）
        for (int j = 0; j < i; ++j) {
            const ExposeItem& o = vecAll[j];   // 20261015 ZJH 前面的一项
            if (o.eKind == item.eKind && o.eType == item.eType && o.nSlot == item.nSlot) {  // 20261015 ZJH 种类、类型、位号都相同 = 同一个 PLC 地址
                // 20261015 ZJH Q13c 评审 A-M4：一次多参数 arg（名字里带「%3」也不会被替换）
                add(i, QCoreApplication::translate("SolutionInterface", "「%1」与「%2」都是 %3 第 %4 位").arg(item.strName, o.strName, exposeTypeName(item.eType), QString::number(item.nSlot)),
                    ExposeProblemKind::SlotClash, slotGroupKey(item));  // 20261015 ZJH 点出两个名字与地址
                break;  // 20261015 ZJH 一项只报一次撞位号
            }
        }
        // 20261015 ZJH Q13c 评审 A-M5：同一节点同种类同引用开放了两次（页面按节点 + 引用认项，两项会分不清）
        for (int j = 0; j < i; ++j) {
            if (refGroupKey(vecAll[j]) == strId) {   // 20261015 ZJH 前面已有同一个引用
                add(i, QCoreApplication::translate("SolutionInterface", "「%1」与「%2」开放的是同一个 %3（%4 · %5）").arg(item.strName, vecAll[j].strName, item.strRef, item.strStation, item.strNode),  // 20261015 ZJH 重复引用（分组问题）
                    ExposeProblemKind::DuplicateRef, strId);   // 20261015 ZJH 点出两个名字与引用
                break;  // 20261015 ZJH 一项只报一次
            }
        }
        const StationDef* pDef = sol.station(item.strStation);              // 20261015 ZJH 它所在的工位
        const FlowNode* pNode = pDef ? pDef->flow.node(item.strNode) : nullptr;   // 20261015 ZJH 它所在的节点
        if (!pNode) {   // 20261015 ZJH 节点不在了（收齐之后方案又变了）
            add(i, QCoreApplication::translate("SolutionInterface", "「%1」引用的节点 %2 · %3 不在了").arg(item.strName, item.strStation, item.strNode),  // 20261015 ZJH 节点不在（单项问题）
                ExposeProblemKind::MissingNode, strId);  // 20261015 ZJH 说清工位与节点
            continue;  // 20261015 ZJH 没有节点，后面几条核不了
        }
        if (!isLocalStation(*pDef)) {   // 20261015 ZJH R5：远程工位
            add(i, QCoreApplication::translate("SolutionInterface", "「%1」在远程工位 %2 上：远程工位的结果到不了主机、参数主机也改不了，不能开放").arg(item.strName, item.strStation),  // 20261015 ZJH 远程工位（单项问题）
                ExposeProblemKind::RemoteStation, strId);  // 20261015 ZJH 说原因
        }
        if (item.eKind == ExposeKind::Param && pNode->paramLocked(item.strRef)) {   // 20261015 ZJH R6：锁定的参数（装配主干）
            add(i, QCoreApplication::translate("SolutionInterface", "「%1」引用的参数 %2 是锁定的，不能开放").arg(item.strName, item.strRef),  // 20261015 ZJH 锁定参数（单项问题）
                ExposeProblemKind::LockedParam, strId);  // 20261015 ZJH 说原因
        }
        if (!pRegistry) continue;   // 20261015 ZJH 没给注册表：只核结构
        QString strWhyNot;   // 20261015 ZJH 不能开放的原因
        const QVector<ExposeType> vecTypes = exposeTypesFor(item.eKind, pNode->strType, item.strRef, *pRegistry, &strWhyNot);   // 20261015 ZJH 能开放成什么
        if (vecTypes.isEmpty()) {   // 20261015 ZJH 引用不在 / 不能开放
            add(i, QCoreApplication::translate("SolutionInterface", "「%1」：%2").arg(item.strName, strWhyNot), ExposeProblemKind::NotExposable, strId);  // 20261015 ZJH 名字 + 对应表给的原因
        } else if (!vecTypes.contains(item.eType)) {   // 20261015 ZJH 类型对不上（算子升级后字段类型变了）
            add(i, QCoreApplication::translate("SolutionInterface", "「%1」的类型 %2 对不上（应是 %3）").arg(item.strName, exposeTypeName(item.eType), exposeTypeName(vecTypes.first())),  // 20261015 ZJH 类型对不上（单项问题）
                ExposeProblemKind::TypeMismatch, strId);  // 20261015 ZJH 给出该用的缺省类型
        }
    }
    return vec;   // 20261015 ZJH 没有问题 = 空
}

// 20261015 ZJH Q13c 评审 A-I1：改后比改前多出来的问题——单项问题按「类别 | 身份」新出现；分组问题按组里的项数变多
QVector<ExposeProblem> newExposeProblems(const QVector<ExposeItem>& vecBefore, const QVector<ExposeProblem>& vecProbBefore,
                                          const QVector<ExposeItem>& vecAfter, const QVector<ExposeProblem>& vecProbAfter) {  // 20261015 ZJH 续行：改后的清单与问题
    QSet<QString> setBefore;   // 20261015 ZJH 改前就有的单项问题「类别 | 身份」
    for (const ExposeProblem& p : vecProbBefore) {   // 20261015 ZJH 逐条记下
        if (!isGroupProblem(p.eKind)) setBefore.insert(QString::number(static_cast<int>(p.eKind)) + QLatin1Char('#') + p.strKey);  // 20261015 ZJH 只记单项问题（分组问题下面按人数判）
    }
    QVector<ExposeProblem> vecNew;   // 20261015 ZJH 新的
    QSet<QString> setGroupDone;      // 20261015 ZJH 已判过的组（一组只判一次、报第一条）
    for (const ExposeProblem& p : vecProbAfter) {   // 20261015 ZJH 按核对顺序（结果稳定）
        const QString strTag = QString::number(static_cast<int>(p.eKind)) + QLatin1Char('#') + p.strKey;   // 20261015 ZJH 类别 | 键
        if (isGroupProblem(p.eKind)) {   // 20261015 ZJH 分组：组里的项数比改前多 = 这次改动带进来的（删项、改名不会让组变大）
            if (setGroupDone.contains(strTag)) continue;   // 20261015 ZJH 同一组后面几条不再判
            setGroupDone.insert(strTag);  // 20261015 ZJH 记为判过
            if (groupSize(vecAfter, p.eKind, p.strKey) > groupSize(vecBefore, p.eKind, p.strKey)) vecNew.push_back(p);   // 20261015 ZJH 组变大了
        } else if (!setBefore.contains(strTag)) {   // 20261015 ZJH 单项：改前这一项没有这类问题
            vecNew.push_back(p);  // 20261015 ZJH 新冒出来的单项问题
        }
    }
    return vecNew;   // 20261015 ZJH 交回
}

// 20261015 ZJH 某种类 × 类型下最小的空位号（新开放项分位号用；取消开放留下的空位会被先填上）
int nextFreeSlot(const QVector<ExposeItem>& vecAll, ExposeKind eKind, ExposeType eType) {
    QSet<int> setUsed;   // 20261015 ZJH 这个种类 × 类型已用的位号
    for (const ExposeItem& item : vecAll) {  // 20261015 ZJH 逐项收集已用位号
        if (item.eKind == eKind && item.eType == eType) setUsed.insert(item.nSlot);  // 20261015 ZJH 只数同种类同类型的（不同类型各自分区）
    }
    int n = 0;                         // 20261015 ZJH 从 0 起找
    while (setUsed.contains(n)) ++n;   // 20261015 ZJH 跳过已用的
    return n;                          // 20261015 ZJH 最小的空位号
}

// 20261015 ZJH 起一个全方案不撞的名字：基础名没人用就用它，撞了依次试「基础名 2」「基础名 3」……
QString uniqueExposeName(const QVector<ExposeItem>& vecAll, const QString& strBase) {
    const auto used = [&vecAll](const QString& strName) {   // 20261015 ZJH 这个名字有没有人用（不分大小写）
        for (const ExposeItem& item : vecAll) {  // 20261015 ZJH 逐项比名字
            if (QString::compare(item.strName, strName, Qt::CaseInsensitive) == 0) return true;  // 20261015 ZJH 有人用了
        }
        return false;  // 20261015 ZJH 没人用
    };
    const QString strTrim = strBase.trimmed().isEmpty() ? QCoreApplication::translate("SolutionInterface", "开放项") : strBase.trimmed();   // 20261015 ZJH 空名兜底
    if (!used(strTrim)) return strTrim;   // 20261015 ZJH 没人用：就是它
    for (int n = 2;; ++n) {               // 20261015 ZJH 加序号直到不撞
        const QString strTry = QStringLiteral("%1 %2").arg(strTrim).arg(n);  // 20261015 ZJH 候选：基础名 + 空格 + 序号
        if (!used(strTry)) return strTry;  // 20261015 ZJH 不撞就用它（项数有限，必然能停）
    }
}

namespace {
// 20261015 ZJH 一个值能不能当数（布尔、整数、浮点；文字不算——「12」写进 REAL 是配置错，不悄悄转）
bool isNumberLike(const QVariant& v) {
    const int nType = v.metaType().id();   // 20261015 ZJH 值的类型
    return nType == QMetaType::Bool || isIntegerMeta(nType) || isFloatMeta(nType);  // 20261015 ZJH 三类之一就算数
}

// 20261015 ZJH 整数类：先在 double 上判范围、钳到边上再取整（MSVC 的 llround 超范围返回 0，不能先取整再判）
void toBoundedInt(double dValue, double dMin, double dMax, ExposedValue* pOut) {
    double d = dValue;                                   // 20261015 ZJH 要转的数
    if (!std::isfinite(d)) {                             // 20261015 ZJH 非数 / 无穷：转不了
        pOut->nFlags |= exposeflag::kNotConvertible;  // 20261015 ZJH 标「转不了」，值留空
        return;  // 20261015 ZJH 不置有效位
    }
    if (d < dMin || d > dMax) {                          // 20261015 ZJH 越界：钳到边上、标出来
        d = d < dMin ? dMin : dMax;  // 20261015 ZJH 小于下限取下限，否则取上限
        pOut->nFlags |= exposeflag::kOutOfRange;  // 20261015 ZJH 标「越界」，让 PLC 知道值被钳过
    }
    pOut->value = QVariant::fromValue(static_cast<qint32>(std::llround(d)));   // 20261015 ZJH 范围已核过：llround 安全
    pOut->nFlags |= exposeflag::kValid;                  // 20261015 ZJH 有效
}

// 20261015 ZJH UTF-8 截到 nBytes 字节以内、不劈字（按字符一个个加，加不下就停）
QString truncateUtf8(const QString& str, int nBytes, bool* pbCut) {
    if (str.toUtf8().size() <= nBytes) {                 // 20261015 ZJH 放得下：原样
        if (pbCut) *pbCut = false;  // 20261015 ZJH 没截
        return str;  // 20261015 ZJH 原样交回
    }
    QString strOut;                                      // 20261015 ZJH 截出来的
    int nUsed = 0;                                       // 20261015 ZJH 已用字节
    const QList<uint> lstCodes = str.toUcs4();           // 20261015 ZJH 按码点走（代理对不劈开）
    for (uint nCode : lstCodes) {  // 20261015 ZJH 一个码点一个码点往里加
        const QString strChar = QString::fromUcs4(reinterpret_cast<const char32_t*>(&nCode), 1);   // 20261015 ZJH 一个字
        const int nLen = static_cast<int>(strChar.toUtf8().size());   // 20261015 ZJH 它占几个字节
        if (nUsed + nLen > nBytes) break;                // 20261015 ZJH 加不下：停
        strOut += strChar;  // 20261015 ZJH 放得下：整字加进去
        nUsed += nLen;  // 20261015 ZJH 累计已用字节
    }
    if (pbCut) *pbCut = true;  // 20261015 ZJH 走到这里一定截过
    return strOut;                                       // 20261015 ZJH 截过的
}
}   // namespace

// 20261019 ZJH Q14e：多值里的一个值按开放项类型转（同首值的口径：数值才转布尔 / 整数 / 浮点；布尔 / 整数不收非有限值、浮点不收 NaN；整数钳位取整、浮点钳到 FLT_MAX，文字截 32 字节）；转不了返回空
static QVariant convertExposeValue(const QVariant& v, ExposeType eType) {
    switch (eType) {   // 20261019 ZJH 按类型
        case ExposeType::Bool:   // 20261019 ZJH 布尔
            if (!isNumberLike(v) || !std::isfinite(v.toDouble())) return QVariant();   // 20261019 ZJH 文字 / NaN / 无穷：转不了
            return v.toBool();   // 20261019 ZJH 非 0 即真
        case ExposeType::Int:    // 20261019 ZJH 16 位整数
        case ExposeType::DInt: {   // 20261019 ZJH 32 位整数
            if (!isNumberLike(v)) return QVariant();   // 20261019 ZJH 文字：转不了
            const double d = v.toDouble();   // 20261019 ZJH 要转的数
            if (!std::isfinite(d)) return QVariant();   // 20261019 ZJH NaN / ±无穷：转不了（评审 B-D6：同首值 toBoundedInt 的口径）
            const double dLo = eType == ExposeType::Int ? -32768.0 : static_cast<double>(INT32_MIN);   // 20261019 ZJH 下限
            const double dHi = eType == ExposeType::Int ? 32767.0 : static_cast<double>(INT32_MAX);    // 20261019 ZJH 上限
            return static_cast<qint32>(std::llround(std::clamp(d, dLo, dHi)));   // 20261019 ZJH 先在 double 上钳再取整（MSVC llround 超范围返回 0）
        }
        case ExposeType::Real: {   // 20261019 ZJH 32 位浮点
            if (!isNumberLike(v)) return QVariant();   // 20261019 ZJH 文字：转不了
            const double d = v.toDouble();   // 20261019 ZJH 要转的数
            if (std::isnan(d)) return QVariant();   // 20261019 ZJH NaN：转不了
            return QVariant::fromValue(static_cast<float>(std::clamp(d, static_cast<double>(-FLT_MAX), static_cast<double>(FLT_MAX))));   // 20261019 ZJH 钳到 float 范围（含 ±无穷）
        }
        case ExposeType::String:   // 20261019 ZJH 定长文字
            return truncateUtf8(v.toString(), kExposeStringBytes, nullptr);   // 20261019 ZJH 截到 32 字节以内、不劈字
    }
    return QVariant();   // 20261019 ZJH 不会到这里（枚举已穷举）
}

// 20261015 ZJH 从一轮的结果表里抄一项开放结果的值：按类型转换并打标志（本轮算出、有效、多值、转不了、越界、截断）
ExposedValue captureExposedValue(const ExposeItem& item, const abi::ResultTable& table) {
    ExposedValue out;              // 20261015 ZJH 这一项这一轮的值
    out.strName = item.strName;  // 20261015 ZJH 名字、类型、位号原样带上，消费方不必再查清单
    out.eType = item.eType;  // 20261015 ZJH 类型
    out.nSlot = item.nSlot;  // 20261015 ZJH 位号
    out.strNode = item.strNode;  // 20261015 ZJH Q13c 评审 B-Q4：节点与引用也带上（改名之后按它们认项）
    out.strRef = item.strRef;    // 20261015 ZJH 输出字段名
    // 20261015 ZJH 节点这一轮没跑（条件分支没走、没有可测）：本轮没算、无效
    if (abi::isBranchSkipped(table, item.strNode)) return out;
    const QString strKey = abi::ResultTable::keyOf(item.strNode, item.strRef);   // 20261015 ZJH 「节点.字段」
    if (!table.hasScalar(strKey)) return out;            // 20261015 ZJH 没写这个字段（没跑到、中止、出错）：本轮没算
    out.nFlags |= exposeflag::kComputed;                 // 20261015 ZJH 本轮算出来了
    const QVariantList lst = table.scalar(strKey);       // 20261015 ZJH 标量一律是列表
    if (lst.isEmpty()) {   // 20261015 ZJH Q13c 评审 A-M2：跑了、写的是空列表（什么都没找到）：算了但没有值，不置有效
        out.nFlags |= exposeflag::kEmpty;  // 20261015 ZJH 标「空列表」，与「没写」区分开
        return out;  // 20261015 ZJH 值留空、不置有效
    }
    if (lst.size() > 1) {   // 20261015 ZJH 多个值：只取第一个（同 MERLIC 元组只传首值）
        out.nFlags |= exposeflag::kMulti;   // 20261015 ZJH 标「多值」
        // 20261019 ZJH Q14e（设计 R4）：界面的表格 / 函数图要整串——前 kExposeMaxValues 个逐个按同一类型转（转不了的留空）
        const int nTake = static_cast<int>(std::min<qsizetype>(lst.size(), kExposeMaxValues));   // 20261019 ZJH 抄几个
        out.lstValues.reserve(nTake);   // 20261019 ZJH 预留
        for (int i = 0; i < nTake; ++i) out.lstValues << convertExposeValue(lst.at(i), item.eType);   // 20261019 ZJH 逐个转
    }
    const QVariant& first = lst.first();                 // 20261015 ZJH 第一个值
    switch (item.eType) {   // 20261015 ZJH 按类型转
        case ExposeType::Bool:  // 20261015 ZJH 布尔：数值非 0 即真
            if (!isNumberLike(first)) { out.nFlags |= exposeflag::kNotConvertible; break; }   // 20261015 ZJH 文字等：转不了
            if (!std::isfinite(first.toDouble())) { out.nFlags |= exposeflag::kNotConvertible; break; }   // 20261015 ZJH Q13c 评审 A-M3：NaN / 无穷不当真假（NaN 转布尔是真）
            out.value = first.toBool();  // 20261015 ZJH 转布尔
            out.nFlags |= exposeflag::kValid;  // 20261015 ZJH 有效
            break;  // 20261015 ZJH 转完
        case ExposeType::Int:  // 20261015 ZJH 16 位整数
        case ExposeType::DInt: {  // 20261015 ZJH 32 位整数，与 INT 共用一段，只是范围不同
            if (!isNumberLike(first)) { out.nFlags |= exposeflag::kNotConvertible; break; }  // 20261015 ZJH 文字等：转不了
            const bool bShort = item.eType == ExposeType::Int;   // 20261015 ZJH 16 位还是 32 位
            toBoundedInt(first.toDouble(), bShort ? -32768.0 : static_cast<double>(INT32_MIN), bShort ? 32767.0 : static_cast<double>(INT32_MAX), &out);  // 20261015 ZJH 按位宽给上下限，钳位取整
            break;  // 20261015 ZJH 转完
        }
        case ExposeType::Real: {  // 20261015 ZJH 32 位浮点
            if (!isNumberLike(first)) { out.nFlags |= exposeflag::kNotConvertible; break; }  // 20261015 ZJH 文字等：转不了
            double d = first.toDouble();                 // 20261015 ZJH 要转的数
            if (std::isnan(d)) { out.nFlags |= exposeflag::kNotConvertible; break; }   // 20261015 ZJH Q13c 评审 A-M3 / B-M5：NaN 交给 PLC 比较全是假——转不了（同整数口径）
            if (d > FLT_MAX || d < -FLT_MAX) {   // 20261015 ZJH 超出 32 位浮点（含 ±无穷）：钳到边上、标出来（先比再转 float）
                d = d > 0 ? FLT_MAX : -FLT_MAX;  // 20261015 ZJH 按符号钳到最大 / 最小
                out.nFlags |= exposeflag::kOutOfRange;  // 20261015 ZJH 标「越界」
            }
            out.value = QVariant::fromValue(static_cast<float>(d));  // 20261015 ZJH 存成 float（PLC 的 REAL 是 32 位）
            out.nFlags |= exposeflag::kValid;  // 20261015 ZJH 有效
            break;  // 20261015 ZJH 转完
        }
        case ExposeType::String: {  // 20261015 ZJH 定长文字
            bool bCut = false;                           // 20261015 ZJH 截没截
            out.value = truncateUtf8(first.toString(), kExposeStringBytes, &bCut);  // 20261015 ZJH 截到 32 字节以内、不劈字
            if (bCut) out.nFlags |= exposeflag::kTruncated;  // 20261015 ZJH 截过：标「截断」
            out.nFlags |= exposeflag::kValid;  // 20261015 ZJH 截过也算有效
            break;  // 20261015 ZJH 转完
        }
    }
    return out;   // 20261015 ZJH 交回
}

// 20261015 ZJH 按清单逐项抄值（工位线程每轮调一次；顺序与清单一致）
QVector<ExposedValue> captureExposedValues(const QVector<ExposeItem>& vecItems, const abi::ResultTable& table) {
    QVector<ExposedValue> vec;            // 20261015 ZJH 一组
    vec.reserve(vecItems.size());  // 20261015 ZJH 先按项数预留，免得逐项扩容
    for (const ExposeItem& item : vecItems) vec.push_back(captureExposedValue(item, table));   // 20261015 ZJH 逐项抄
    return vec;                           // 20261015 ZJH 交回
}

// 20261015 ZJH Q13c 评审 A-Q3：节点没跑成的值摘掉「有效」、标 kNodeFailed（值照留，页面看得到是什么）
void markFailedNodeValues(QVector<ExposedValue>& vecValues, const QVector<ExposeItem>& vecItems, const QHash<QString, abi::ToolStatus>& mapStatus) {
    for (qsizetype i = 0; i < vecValues.size() && i < vecItems.size(); ++i) {   // 20261015 ZJH 值与清单一一对应
        const auto it = mapStatus.constFind(vecItems[i].strNode);   // 20261015 ZJH 这个节点这一轮的状态
        if (it == mapStatus.cend()) continue;                       // 20261015 ZJH 没跑（不在报告里）：抄值时已是「本轮没算」
        const abi::ToolStatus e = it.value();  // 20261015 ZJH 取出状态值
        if (e == abi::ToolStatus::Ok || e == abi::ToolStatus::NotFound || e == abi::ToolStatus::Skipped) continue;   // 20261015 ZJH 跑完了（没找到也是跑完了）/ 跳过：不动
        vecValues[i].nFlags &= static_cast<quint8>(~exposeflag::kValid);   // 20261015 ZJH 输入坏、配置错、失败、超时、中止：值不可信
        vecValues[i].nFlags |= exposeflag::kNodeFailed;                     // 20261015 ZJH 标出来
    }
}

// 20261015 ZJH Q13c 评审 A-Q1：只留运行器手上的流程里抄得到的项（节点在、节点的类型有这个输出字段）
QVector<ExposeItem> exposesRunnableOn(const QVector<ExposeItem>& vecItems, const Flow& flow, const ToolRegistry& registry) {
    QVector<ExposeItem> vec;   // 20261015 ZJH 留下的
    for (const ExposeItem& item : vecItems) {   // 20261015 ZJH 逐项
        const FlowNode* pNode = flow.node(item.strNode);   // 20261015 ZJH 运行器流程里的这个节点
        if (!pNode) continue;                              // 20261015 ZJH 不在（改了名、重装还没做完）：丢，重装时按新流程读
        bool bField = false;                               // 20261015 ZJH 这个类型有没有这个输出字段
        for (const abi::FieldDesc& f : registry.outputFields(pNode->strType)) bField = bField || f.strName == item.strRef;  // 20261015 ZJH 在这个类型的输出字段里找引用
        if (bField) vec.push_back(item);                   // 20261015 ZJH 抄得到：留
    }
    return vec;   // 20261015 ZJH 交回
}

}   // namespace quartz::vision
