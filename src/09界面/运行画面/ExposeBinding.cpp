#include "ExposeBinding.h"
#include "I18n.h"                // 20261019 ZJH trTool：插件给的单位、选项文字按界面语言
#include "Solution.h"
#include "SolutionInterface.h"   // 20261019 ZJH collectExposes / exposeTypeName
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <algorithm>   // 20261019 ZJH std::min（选项表两张取较短）
#include <cmath>       // 20261019 ZJH std::llround（整数参数四舍五入）
#include <limits>

namespace quartz::ui {  // 20261019 ZJH 界面层命名空间

namespace {  // 20261019 ZJH 本文件私有

// 20261019 ZJH 在节点类型的规格表里找键；找到写进 *pOut 返回真
bool findSpec(const vision::ToolRegistry& registry, const QString& strType, const QString& strKey, abi::ParamSpec* pOut) {
    for (const abi::ParamSpec& s : registry.paramSpecs(strType)) {   // 20261019 ZJH 逐条规格（未知类型是空表）
        if (s.strKey == strKey) {   // 20261019 ZJH 键对上
            *pOut = s;   // 20261019 ZJH 交出去
            return true;   // 20261019 ZJH 找到
        }
    }
    return false;   // 20261019 ZJH 规格表里没有这个键
}

// 20261019 ZJH 种类的显示名
QString kindText(vision::ExposeKind eKind) {
    return eKind == vision::ExposeKind::Param ? QCoreApplication::translate("quartz::ui::ExposeBinding", "参数") : QCoreApplication::translate("quartz::ui::ExposeBinding", "结果");   // 20261019 ZJH 参数 / 结果
}

// 20261019 ZJH 规格是不是数字（整数 / 小数）
bool isNumberSpec(const abi::ParamSpec& s) {
    return s.type == abi::ParamType::Int || s.type == abi::ParamType::Double;   // 20261019 ZJH 调整框只改这两种
}

}  // namespace

// 20261019 ZJH 设计页下拉的开放项（见头文件）
QVector<UiExposeEntry> uiExposeEntriesOf(const vision::Solution& sol, const vision::ToolRegistry& registry) {
    QVector<UiExposeEntry> vec;   // 20261019 ZJH 结果
    for (const vision::ExposeItem& it : vision::collectExposes(sol)) {   // 20261019 ZJH 全方案的开放项（工位顺序 × 节点 × 项）
        const vision::StationDef* pSt = sol.station(it.strStation);   // 20261019 ZJH 所在工位
        // 20261019 ZJH 取舍 T3-i（评审 B-G8）：从机工位的不列——参数改了不下发、结果到不了本机；判据与 exposeBindingOf 的只读原因同一个
        if (pSt && pSt->strExecutor.startsWith(QStringLiteral("slave:"))) continue;
        UiExposeEntry e;   // 20261019 ZJH 一项
        e.strName = it.strName;   // 20261019 ZJH 名字
        e.eKind = it.eKind;   // 20261019 ZJH 种类
        e.eType = it.eType;   // 20261019 ZJH 类型
        e.strStation = it.strStation;   // 20261019 ZJH 工位
        e.strNode = it.strNode;   // 20261019 ZJH 节点
        if (it.eKind == vision::ExposeKind::Param) {   // 20261019 ZJH 参数：看规格是不是数字
            const vision::StationDef* pDef = sol.station(it.strStation);   // 20261019 ZJH 工位
            const vision::FlowNode* pNode = pDef ? pDef->flow.node(it.strNode) : nullptr;   // 20261019 ZJH 节点
            abi::ParamSpec spec;   // 20261019 ZJH 规格
            e.bNumberSpec = pNode && findSpec(registry, pNode->strType, it.strRef, &spec) && isNumberSpec(spec);   // 20261019 ZJH 找得到且是数字
        }
        vec << e;   // 20261019 ZJH 收下
    }
    return vec;   // 20261019 ZJH 全部
}

// 20261019 ZJH 这个种类的控件能不能连这一项（见头文件，R1）
bool exposeFitsKind(const QString& strKind, const UiExposeEntry& e) {
    const bool bParam = e.eKind == vision::ExposeKind::Param;   // 20261019 ZJH 是参数
    if (strKind == QLatin1String("paramSpin")) {   // 20261019 ZJH 调整框：数字参数（INT / DINT / REAL 且规格是整数 / 小数）
        const bool bNumType = e.eType == vision::ExposeType::Int || e.eType == vision::ExposeType::DInt || e.eType == vision::ExposeType::Real;   // 20261019 ZJH 对外类型是数
        return bParam && bNumType && e.bNumberSpec;   // 20261019 ZJH 选项型参数（DINT 的选项）不列：用组合框
    }
    if (strKind == QLatin1String("paramCheck")) return bParam && e.eType == vision::ExposeType::Bool;   // 20261019 ZJH 复选框：BOOL 参数
    if (strKind == QLatin1String("paramCombo")) return bParam && e.eType != vision::ExposeType::Bool;   // 20261019 ZJH 组合框：BOOL 以外的参数
    if (strKind == QLatin1String("label")) return true;   // 20261019 ZJH 标签：参数结果都能显示
    if (strKind == QLatin1String("indicator")) return e.eType != vision::ExposeType::String;   // 20261019 ZJH 灯：文字判不了好坏
    if (strKind == QLatin1String("table")) return true;   // 20261019 ZJH Q14e（R11）：表格——参数结果都能显示
    if (strKind == QLatin1String("functionPlot")) return !bParam && e.eType != vision::ExposeType::String;   // 20261019 ZJH Q14e（R11）：函数图——数值结果（参数的值不随件变）
    return false;   // 20261019 ZJH 别的种类不连开放项
}

// 20261019 ZJH 下拉里一项的显示（见头文件）
QString uiExposeEntryText(const UiExposeEntry& e) {
    // 20261019 ZJH 「名字 — 工位 · 参数 DINT」：同名的不会有（全方案唯一），工位与种类帮人认
    return QStringLiteral("%1 — %2 · %3 %4").arg(e.strName, e.strStation, kindText(e.eKind), vision::exposeTypeName(e.eType));
}

// 20261019 ZJH 按名字找开放项、取规格、核结构上的只读原因（见头文件）
ExposeBinding exposeBindingOf(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strName) {
    ExposeBinding b;   // 20261019 ZJH 结果
    b.strName = strName.trimmed();   // 20261019 ZJH 去掉首尾空白（手填时多打的空格）
    if (b.strName.isEmpty()) {   // 20261019 ZJH 没填
        b.strBlock = QCoreApplication::translate("quartz::ui::ExposeBinding", "没有连开放项：在属性「开放项」里选");   // 20261019 ZJH 说怎么连
        return b;   // 20261019 ZJH 没连
    }
    for (const vision::ExposeItem& it : vision::collectExposes(sol)) {   // 20261019 ZJH 全方案逐项
        if (QString::compare(it.strName, b.strName, Qt::CaseInsensitive) == 0) {   // 20261019 ZJH 名字不分大小写（同方案核对的口径）
            b.bFound = true;   // 20261019 ZJH 找到
            b.item = it;   // 20261019 ZJH 记下那一项
            break;   // 20261019 ZJH 名字全方案唯一：第一个就是
        }
    }
    if (!b.bFound) {   // 20261019 ZJH 改名 / 删掉了，或手填打错
        b.strBlock = QCoreApplication::translate("quartz::ui::ExposeBinding", "找不到开放项「%1」").arg(b.strName);   // 20261019 ZJH 点名
        return b;   // 20261019 ZJH 断了
    }
    const vision::StationDef* pDef = sol.station(b.item.strStation);   // 20261019 ZJH 工位（收齐时填的，一定在）
    const bool bSlave = pDef && pDef->strExecutor.startsWith(QStringLiteral("slave:"));   // 20261019 ZJH 在从机上跑的工位
    if (b.item.eKind != vision::ExposeKind::Param) {   // 20261019 ZJH 结果：本来就只读，不取规格
        // 20261019 ZJH 评审 B-D7：从机工位的结果到不了本机（Q13c 核对也这么说）——不让标签说「还没跑过」
        if (bSlave) b.strBlock = QCoreApplication::translate("quartz::ui::ExposeBinding", "「%1」在从机工位「%2」上：开放结果到不了本机，请在从机上看").arg(b.item.strName, b.item.strStation);
        return b;   // 20261019 ZJH 结果到此为止
    }
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(b.item.strNode) : nullptr;   // 20261019 ZJH 节点
    if (pNode) b.bHasSpec = findSpec(registry, pNode->strType, b.item.strRef, &b.spec);   // 20261019 ZJH 取规格（范围、小数、选项、单位）
    if (bSlave) {   // 20261019 ZJH 从机工位：改了不下发（同运行画面改判定限）
        b.strBlock = QCoreApplication::translate("quartz::ui::ExposeBinding", "「%1」在从机工位「%2」上：这里改的不会下发到从机——请到从机上改").arg(b.item.strName, b.item.strStation);   // 20261019 ZJH 说去哪改
    } else if (!pNode) {   // 20261019 ZJH 节点没了（收齐之后不会，防御）
        b.strBlock = QCoreApplication::translate("quartz::ui::ExposeBinding", "找不到节点「%1」").arg(b.item.strNode);   // 20261019 ZJH 点名
    } else if (!b.bHasSpec) {   // 20261019 ZJH 规格表里没有这个键（插件没装 / 换了版本）
        b.strBlock = QCoreApplication::translate("quartz::ui::ExposeBinding", "找不到参数「%1」的规格（节点类型 %2）").arg(b.item.strRef, pNode->strType);   // 20261019 ZJH 点名
    } else if (pNode->paramLocked(b.item.strRef)) {   // 20261019 ZJH 锁定的参数：setParam 也会拒
        b.strBlock = QCoreApplication::translate("quartz::ui::ExposeBinding", "参数「%1」已锁定").arg(b.item.strRef);   // 20261019 ZJH 说原因
    }
    return b;   // 20261019 ZJH 连上了
}

// 20261019 ZJH 由连接反推下拉项（见头文件）
UiExposeEntry exposeEntryOf(const ExposeBinding& b) {
    UiExposeEntry e;   // 20261019 ZJH 结果
    e.strName = b.item.strName;   // 20261019 ZJH 名字（方案里的写法）
    e.eKind = b.item.eKind;   // 20261019 ZJH 种类
    e.eType = b.item.eType;   // 20261019 ZJH 类型
    e.strStation = b.item.strStation;   // 20261019 ZJH 工位
    e.strNode = b.item.strNode;   // 20261019 ZJH 节点
    e.bNumberSpec = b.bHasSpec && isNumberSpec(b.spec);   // 20261019 ZJH 与 uiExposeEntriesOf 同一个判据
    return e;   // 20261019 ZJH 交出
}

// 20261019 ZJH 参数此刻在方案里的值（见头文件）
QVariant exposeParamValue(const vision::Solution& sol, const ExposeBinding& b) {
    if (!b.bFound || b.item.eKind != vision::ExposeKind::Param) return QVariant();   // 20261019 ZJH 没连上 / 是结果：没有方案值
    const vision::StationDef* pDef = sol.station(b.item.strStation);   // 20261019 ZJH 工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(b.item.strNode) : nullptr;   // 20261019 ZJH 节点
    if (!pNode) return QVariant();   // 20261019 ZJH 节点没了
    if (pNode->params.contains(b.item.strRef)) return pNode->params.value(b.item.strRef);   // 20261019 ZJH 节点写过：方案里的值
    return b.bHasSpec ? b.spec.varDefault : QVariant();   // 20261019 ZJH 没写过：规格缺省（同配方参数和结果页）
}

// 20261019 ZJH 值的显示文字（见头文件）
QString exposeDisplayText(const QVariant& value, vision::ExposeType eType, int nDecimals, const QString& strSuffix) {
    if (!value.isValid()) return QStringLiteral("—");   // 20261019 ZJH 没有值
    QString str;   // 20261019 ZJH 值的文字
    switch (eType) {   // 20261019 ZJH 按对外类型
        case vision::ExposeType::Bool:   // 20261019 ZJH 布尔：是 / 否（不接单位）
            return value.toBool() ? QCoreApplication::translate("quartz::ui::ExposeBinding", "是") : QCoreApplication::translate("quartz::ui::ExposeBinding", "否");   // 20261019 ZJH 返回是 / 否
        case vision::ExposeType::Real:   // 20261019 ZJH 小数：按小数位数（0–8）
            str = QString::number(value.toDouble(), 'f', qBound(0, nDecimals, 8));   // 20261019 ZJH 固定小数位（float 的尾数噪声不露出来）
            break;
        case vision::ExposeType::Int:   // 20261019 ZJH 16 位整数
        case vision::ExposeType::DInt:  // 20261019 ZJH 32 位整数
            str = QString::number(value.toLongLong());   // 20261019 ZJH 整数原样
            break;
        case vision::ExposeType::String:   // 20261019 ZJH 文字原样
            str = value.toString();   // 20261019 ZJH 原文
            break;
    }
    if (!strSuffix.isEmpty()) str += QStringLiteral(" ") + trTool(strSuffix);   // 20261019 ZJH 单位：空一格（同数值面板 formatBoundValue）
    return str;   // 20261019 ZJH 返回显示文字
}

// 20261019 ZJH 参数值的显示文字（见头文件）
QString exposeParamText(const ExposeBinding& b, const QVariant& value, int nDecimals) {
    if (!value.isValid()) return QStringLiteral("—");   // 20261019 ZJH 没有值
    if (b.bHasSpec && b.spec.type == abi::ParamType::Enum) {   // 20261019 ZJH 选项型：显示选项文字
        const int nCount = static_cast<int>(std::min(b.spec.lstEnumText.size(), b.spec.lstEnumValue.size()));   // 20261019 ZJH 两张表取较短的（规格写漏一半时不越界）
        for (int i = 0; i < nCount; ++i) {   // 20261019 ZJH 逐个选项
            if (b.spec.lstEnumValue[i].toString() == value.toString()) return trTool(b.spec.lstEnumText[i]);   // 20261019 ZJH 对上：返回选项文字（按界面语言）
        }
        return value.toString();   // 20261019 ZJH 不在表里（方案被手改）：原样
    }
    const int nDec = nDecimals < 0 ? (b.bHasSpec ? b.spec.nDecimals : 3) : nDecimals;   // 20261019 ZJH 小数位：控件给的优先，否则规格的
    return exposeDisplayText(value, b.item.eType, nDec, b.bHasSpec ? b.spec.strSuffix : QString());   // 20261019 ZJH 其余同结果的写法
}

// 20261019 ZJH 文字换成参数规格的类型（见头文件）
QVariant exposeCoerce(const QString& strRaw, const abi::ParamSpec& spec) {
    const QString s = strRaw.trimmed();   // 20261019 ZJH 去掉首尾空白
    bool bOk = false;   // 20261019 ZJH 换算成没成
    switch (spec.type) {   // 20261019 ZJH 按参数类型
        case abi::ParamType::Int: {   // 20261019 ZJH 整数
            const int n = s.toInt(&bOk);   // 20261019 ZJH 十进制
            return bOk ? QVariant(n) : QVariant();   // 20261019 ZJH 换不了返回无效
        }
        case abi::ParamType::Double: {   // 20261019 ZJH 小数
            const double d = s.toDouble(&bOk);   // 20261019 ZJH 点作小数点（存盘写法）
            return bOk ? QVariant(d) : QVariant();   // 20261019 ZJH 换不了返回无效
        }
        case abi::ParamType::Enum:   // 20261019 ZJH 选项：只认选项表里有的值（setParam 也只收这些）
            for (const QVariant& v : spec.lstEnumValue) {   // 20261019 ZJH 逐个选项值
                if (v.toString() == s) return v;   // 20261019 ZJH 按文字对上：返回表里的那个值（类型与表一致）
            }
            return QVariant();   // 20261019 ZJH 不在表里
        case abi::ParamType::Text:     // 20261019 ZJH 文字
        case abi::ParamType::File:     // 20261019 ZJH 文件路径
        case abi::ParamType::Folder:   // 20261019 ZJH 目录
            return s;   // 20261019 ZJH 原样（去过空白）
        case abi::ParamType::Bool:   // 20261019 ZJH 布尔（复选框管，组合框过滤掉了；防御）
            if (s == QLatin1String("1") || s.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0) return true;    // 20261019 ZJH 真
            if (s == QLatin1String("0") || s.compare(QLatin1String("false"), Qt::CaseInsensitive) == 0) return false;  // 20261019 ZJH 假
            return QVariant();   // 20261019 ZJH 认不出
        case abi::ParamType::Button:   // 20261019 ZJH 按钮、框选：开放不了（exposeTypesFor 也拒）
        case abi::ParamType::Roi:   // 20261019 ZJH 框选：同上
            return QVariant();   // 20261019 ZJH 无效
    }
    return QVariant();   // 20261019 ZJH 走不到（枚举全覆盖）
}

// 20261019 ZJH 组合框的值清单（见头文件）
QVector<ExposeChoice> exposeComboItems(const QString& strCustom, const ExposeBinding& b) {
    QVector<ExposeChoice> vec;   // 20261019 ZJH 结果
    if (!b.bHasSpec) return vec;   // 20261019 ZJH 没有规格：不知道值该是什么类型
    if (!strCustom.trimmed().isEmpty()) {   // 20261019 ZJH 自定义清单优先（同 MERLIC）
        static const QRegularExpression s_reSep(QStringLiteral("[;；\\n]"));   // 20261019 ZJH 分隔：分号、全角分号、换行   // i18n: skip（符号，不是给人看的字）
        for (const QString& strPart : strCustom.split(s_reSep)) {   // 20261019 ZJH 逐项
            const QString strItem = strPart.trimmed();   // 20261019 ZJH 去空白
            if (strItem.isEmpty()) continue;   // 20261019 ZJH 空项（末尾多一个分号）跳过
            const qsizetype nEq = strItem.indexOf(QLatin1Char('='));   // 20261019 ZJH 「值=显示」的等号（显示里还能再有等号）
            const QString strRaw = nEq < 0 ? strItem : strItem.left(nEq).trimmed();   // 20261019 ZJH 值
            QString strText = nEq < 0 ? QString() : strItem.mid(nEq + 1).trimmed();   // 20261019 ZJH 显示
            if (strText.isEmpty()) strText = strRaw;   // 20261019 ZJH 只写了值：显示 = 值
            const QVariant v = exposeCoerce(strRaw, b.spec);   // 20261019 ZJH 换成参数的类型
            if (!v.isValid()) continue;   // 20261019 ZJH 换不了（打错 / 不在选项表）跳过：写进去也会被拒
            bool bDup = false;   // 20261019 ZJH 同一个值写了两次
            for (const ExposeChoice& c : vec) bDup = bDup || c.value.toString() == v.toString();   // 20261019 ZJH 逐个比
            if (!bDup) vec << ExposeChoice{v, strText};   // 20261019 ZJH 第一次出现的留下
        }
        return vec;   // 20261019 ZJH 自定义清单
    }
    if (b.spec.type == abi::ParamType::Enum) {   // 20261019 ZJH 参数自带选项表
        const int nCount = static_cast<int>(std::min(b.spec.lstEnumText.size(), b.spec.lstEnumValue.size()));   // 20261019 ZJH 取较短的
        for (int i = 0; i < nCount; ++i) vec << ExposeChoice{b.spec.lstEnumValue[i], trTool(b.spec.lstEnumText[i])};   // 20261019 ZJH 逐项（文字按界面语言）
    }
    return vec;   // 20261019 ZJH 没有自定义也不是选项型：空（组合框灰、悬停说怎么填）
}

// 20261019 ZJH 正常 / 异常灯（见头文件）
ExposeLight exposeLightOf(const QVariant& value) {
    if (!value.isValid()) return ExposeLight::None;   // 20261019 ZJH 没有值：灰
    if (value.typeId() == QMetaType::Bool) return value.toBool() ? ExposeLight::Ok : ExposeLight::Ng;   // 20261019 ZJH 布尔：真绿假红
    if (value.typeId() == QMetaType::QString) return ExposeLight::None;   // 20261019 ZJH 文字判不了好坏（过滤掉了，防御）
    bool bOk = false;   // 20261019 ZJH 能不能当数
    const double d = value.toDouble(&bOk);   // 20261019 ZJH 整数 / 小数
    if (!bOk) return ExposeLight::None;   // 20261019 ZJH 不是数：灰
    return d != 0.0 ? ExposeLight::Ok : ExposeLight::Ng;   // 20261019 ZJH 非 0 绿、0 红（同 MERLIC「≠ 0 为良」）
}

// 20261019 ZJH 一轮结果里的那一项有没有有效值（见头文件）
bool exposedValueUsable(const vision::ExposedValue& v) {
    return (v.nFlags & vision::exposeflag::kValid) != 0 && v.value.isValid();   // 20261019 ZJH 有效标志 + 值不空
}

// 20261019 ZJH 在一轮的值里找连着的那一项（见头文件）
const vision::ExposedValue* exposedValueOf(const QVector<vision::ExposedValue>& vecValues, const ExposeBinding& b) {
    if (!b.bFound) return nullptr;   // 20261019 ZJH 没连上
    for (const vision::ExposedValue& v : vecValues) {   // 20261019 ZJH 这一轮的逐项
        if (v.strNode == b.item.strNode && v.strRef == b.item.strRef) return &v;   // 20261019 ZJH 节点 + 键对上
    }
    return nullptr;   // 20261019 ZJH 这一轮没有（节点没跑到 / 不是这个工位）
}

// 20261019 ZJH 参数控件要画的状态（见头文件，R4 / R10）
ExposeWidgetState exposeParamStateOf(const QString& strKind, const QVariantMap& mapProps, const ExposeBinding& b, const QVariant& value,
                                     bool bMayControl, const QString& strControlWhy) {   // 20261019 ZJH 续行：产线此刻能不能由界面改、为什么
    ExposeWidgetState s;   // 20261019 ZJH 结果
    s.value = value;   // 20261019 ZJH 方案里此刻的值
    s.strText = mapProps.value(QStringLiteral("text")).toString();   // 20261019 ZJH 复选框的文字
    if (s.strText.isEmpty()) s.strText = b.bFound ? b.item.strName : b.strName;   // 20261019 ZJH 空 = 开放项名
    if (!b.bFound) {   // 20261019 ZJH 没填 / 找不到
        s.strTip = b.strBlock;   // 20261019 ZJH 悬停说为什么
        return s;   // 20261019 ZJH 画「—」
    }
    const UiExposeEntry e = exposeEntryOf(b);   // 20261019 ZJH 与设计页下拉同一个判据
    if (!exposeFitsKind(strKind, e)) {   // 20261019 ZJH 手填了一个这个控件连不了的（结果 / 类型不合）
        UiExposeEntry eLoose = e;   // 20261019 ZJH 评审 B-D3：没有规格时不知道是不是数——先当它是，合用就说「没规格」这个真原因（T1-g：结构上的先说）
        eLoose.bNumberSpec = e.bNumberSpec || !b.bHasSpec;   // 20261019 ZJH 没规格 = 不按「连不了」说
        s.strTip = (!b.strBlock.isEmpty() && exposeFitsKind(strKind, eLoose))   // 20261019 ZJH 有结构上的原因、且不看规格时合用
                       ? b.strBlock   // 20261019 ZJH 找不到规格 / 从机：说那个原因
                       : QCoreApplication::translate("quartz::ui::ExposeBinding", "「%1」是%2 %3：这个控件连不了").arg(b.item.strName, kindText(b.item.eKind), vision::exposeTypeName(b.item.eType));   // 20261019 ZJH 说是什么
        return s;   // 20261019 ZJH 画「—」
    }
    s.bBound = true;   // 20261019 ZJH 连上了
    if (strKind == QLatin1String("paramSpin")) {   // 20261019 ZJH 调整框：范围、小数、单位
        const bool bInt = b.spec.type == abi::ParamType::Int;   // 20261019 ZJH 整数参数（INT / DINT）
        s.nDecimals = bInt ? 0 : qBound(0, mapProps.value(QStringLiteral("decimals"), 4).toInt(), 8);   // 20261019 ZJH 整数 0 位；小数按属性（缺省 4，同 MERLIC）
        double dTypeMin = -1e9;   // 20261019 ZJH 规格没写范围时的下限（小数）
        double dTypeMax = 1e9;    // 20261019 ZJH 上限
        if (b.item.eType == vision::ExposeType::Int) {   // 20261019 ZJH 16 位整数：PLC 那边只放得下这些
            dTypeMin = std::numeric_limits<qint16>::min();   // 20261019 ZJH -32768
            dTypeMax = std::numeric_limits<qint16>::max();   // 20261019 ZJH 32767
        } else if (b.item.eType == vision::ExposeType::DInt) {   // 20261019 ZJH 32 位整数
            dTypeMin = std::numeric_limits<qint32>::min();   // 20261019 ZJH 下限
            dTypeMax = std::numeric_limits<qint32>::max();   // 20261019 ZJH 上限
        }
        s.dMin = b.spec.varMin.isValid() ? b.spec.varMin.toDouble() : dTypeMin;   // 20261019 ZJH 规格的下限优先（setParam 按它钳）
        s.dMax = b.spec.varMax.isValid() ? b.spec.varMax.toDouble() : dTypeMax;   // 20261019 ZJH 规格的上限优先
        if (value.isValid()) {   // 20261019 ZJH 评审 A-2：范围包进方案此刻的值（插件把范围收窄、老值越界时照原样显示，不被钳成别的数、同一项的控件显示同一个值）
            s.dMin = std::min(s.dMin, value.toDouble());   // 20261019 ZJH 下限
            s.dMax = std::max(s.dMax, value.toDouble());   // 20261019 ZJH 上限
        }
        // 20261019 ZJH 评审 A-10：箭头一步——整数 1；小数 0.01（小数位少于 2 时按小数位）。缺省 1.0 在 0–1 的阈值上点一下就到头
        s.dStep = bInt ? 1.0 : std::pow(10.0, -std::min(s.nDecimals, 2));
        if (!b.spec.strSuffix.isEmpty()) s.strSuffix = QStringLiteral(" ") + trTool(b.spec.strSuffix);   // 20261019 ZJH 单位（空一格，调整框后缀照原样贴）
    } else if (strKind == QLatin1String("paramCombo")) {   // 20261019 ZJH 组合框：值清单
        s.vecItems = exposeComboItems(mapProps.value(QStringLiteral("items")).toString(), b);   // 20261019 ZJH 自定义优先、否则选项表
    }
    QString strWhy = b.strBlock;   // 20261019 ZJH 改不了的原因：结构上的（从机 / 锁定 / 没规格）先说
    // 20261019 ZJH 评审 A-2：没有值（节点没写过、规格也没给缺省）——调整框是「—」，点进点出不能写个 0 进去
    if (strWhy.isEmpty() && !value.isValid())
        strWhy = QCoreApplication::translate("quartz::ui::ExposeBinding", "「%1」此刻没有值（节点没写过、规格也没给缺省）").arg(b.item.strName);   // 20261019 ZJH 说原因
    if (strWhy.isEmpty() && strKind == QLatin1String("paramCombo") && mapProps.value(QStringLiteral("readOnly")).toBool())   // 20261019 ZJH 组合框勾了只读
        strWhy = QCoreApplication::translate("quartz::ui::ExposeBinding", "这个组合框设成了只读");   // 20261019 ZJH 说原因
    if (strWhy.isEmpty() && strKind == QLatin1String("paramCombo") && s.vecItems.isEmpty())   // 20261019 ZJH 组合框没有值可选
        strWhy = QCoreApplication::translate("quartz::ui::ExposeBinding", "没有值清单：在属性「值清单」里填（值=显示;值=显示）");   // 20261019 ZJH 说怎么填
    if (strWhy.isEmpty() && !bMayControl)   // 20261019 ZJH 受控没接管（同 MERLIC 写入权限）
        strWhy = strControlWhy.isEmpty() ? QCoreApplication::translate("quartz::ui::ExposeBinding", "产线受控：接管后才能改") : strControlWhy;   // 20261019 ZJH 控制方给的原因优先
    s.bEditable = strWhy.isEmpty();   // 20261019 ZJH 没有原因就能改
    s.strTip = s.bEditable ? QCoreApplication::translate("quartz::ui::ExposeBinding", "开放参数「%1」（%2 · %3）：改了记审计、下一件起生效").arg(b.item.strName, b.item.strStation, b.item.strNode)   // 20261019 ZJH 能改：说改的是哪里
                           : strWhy;   // 20261019 ZJH 改不了：说为什么
    return s;   // 20261019 ZJH 交出状态
}

// 20261019 ZJH 设计页预览的示意状态（见头文件，R9）
ExposeWidgetState exposePreviewState(const QString& strKind, const QVariantMap& mapProps) {
    ExposeWidgetState s;   // 20261019 ZJH 结果
    const QString strName = mapProps.value(QStringLiteral("expose")).toString().trimmed();   // 20261019 ZJH 连的名字
    const QString strShown = QStringLiteral("〈%1〉").arg(strName.isEmpty() ? QCoreApplication::translate("quartz::ui::ExposeBinding", "开放项") : strName);   // 20261019 ZJH 示意字：「〈名字〉」   // i18n: skip（符号，不是给人看的字）
    s.bBound = true;      // 20261019 ZJH 画成连上了的样子
    s.bEditable = true;   // 20261019 ZJH 画成可改的样子（预览不收鼠标）
    s.strText = mapProps.value(QStringLiteral("text")).toString();   // 20261019 ZJH 复选框的文字
    if (s.strText.isEmpty()) s.strText = strShown;   // 20261019 ZJH 空 = 示意名
    if (strKind == QLatin1String("paramSpin")) {   // 20261019 ZJH 调整框：0、0–100、小数按属性
        s.value = 0.0;   // 20261019 ZJH 示意值
        s.dMax = 100.0;   // 20261019 ZJH 示意范围
        s.nDecimals = qBound(0, mapProps.value(QStringLiteral("decimals"), 4).toInt(), 8);   // 20261019 ZJH 属性的小数位（看得出改了小数位）
        s.dStep = std::pow(10.0, -std::min(s.nDecimals, 2));   // 20261019 ZJH 箭头一步（同生产态）
    } else if (strKind == QLatin1String("paramCheck")) {   // 20261019 ZJH 复选框：关
        s.value = false;   // 20261019 ZJH 示意值
    } else if (strKind == QLatin1String("paramCombo")) {   // 20261019 ZJH 组合框：一项示意
        s.vecItems = {ExposeChoice{QVariant(0), strShown}};   // 20261019 ZJH 「〈名字〉」
        s.value = 0;   // 20261019 ZJH 选中那一项
    }
    return s;   // 20261019 ZJH 示意状态
}

// 20261019 ZJH 控件交上来的值换成写进参数的值（见头文件）
QVariant exposeWriteValue(const ExposeBinding& b, const QVariant& value) {
    if (!b.bHasSpec || !value.isValid()) return QVariant();   // 20261019 ZJH 没有规格 / 没有值：不写
    switch (b.spec.type) {   // 20261019 ZJH 按参数类型
        case abi::ParamType::Int: {   // 20261019 ZJH 整数：调整框交的是 double
            bool bOk = false;   // 20261019 ZJH 能不能当数
            const double d = value.toDouble(&bOk);   // 20261019 ZJH 取数
            if (!bOk || d < std::numeric_limits<int>::min() || d > std::numeric_limits<int>::max()) return QVariant();   // 20261019 ZJH 不是数 / 超 int：不写（先在 double 上判范围）
            return QVariant(static_cast<int>(std::llround(d)));   // 20261019 ZJH 四舍五入
        }
        case abi::ParamType::Double: {   // 20261019 ZJH 小数
            bool bOk = false;   // 20261019 ZJH 能不能当数
            const double d = value.toDouble(&bOk);   // 20261019 ZJH 取数
            return bOk ? QVariant(d) : QVariant();   // 20261019 ZJH 不是数不写
        }
        case abi::ParamType::Bool:   // 20261019 ZJH 布尔
            return QVariant(value.toBool());   // 20261019 ZJH 复选框交的是 bool
        default:   // 20261019 ZJH 选项、文字：组合框交的已是值清单里换好的值
            return value;   // 20261019 ZJH 原样
    }
}

// 20261019 ZJH 两个参数值算不算一样（见头文件）
bool exposeSameValue(const QVariant& a, const QVariant& b) {
    if (a.isValid() != b.isValid()) return false;   // 20261019 ZJH 一个有一个没有
    if (!a.isValid()) return true;   // 20261019 ZJH 都没有
    bool bOkA = false;   // 20261019 ZJH a 能不能当数
    bool bOkB = false;   // 20261019 ZJH b 能不能当数
    const bool bTextA = a.typeId() == QMetaType::QString;   // 20261019 ZJH 文字不按数比（"01" 与 "1" 是两个选项值）
    const bool bTextB = b.typeId() == QMetaType::QString;   // 20261019 ZJH 同上
    const double dA = a.toDouble(&bOkA);   // 20261019 ZJH a 的数
    const double dB = b.toDouble(&bOkB);   // 20261019 ZJH b 的数
    if (!bTextA && !bTextB && bOkA && bOkB) return dA == dB;   // 20261019 ZJH 都是数（含布尔）：按数比（int 5 与 double 5.0 一样）
    return a.toString() == b.toString();   // 20261019 ZJH 其余按文字比
}

}  // namespace quartz::ui
