#include "ConditionTool.h"
#include "CheckItem.h"
#include <QMetaType>
#include <QVariantList>
#include <algorithm>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
// 20261031 ZJH 拼一条输出字段声明：字段名、显示名、类型
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType) {
    // 20261031 ZJH 显示名按 UTF-8 解码（源码里是中文字面量）
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; return f;
}

// 20260927 ZJH 纯数值类型（Bool 另算）
bool isNumericType(int nType) {
    // 20261031 ZJH 按元类型编号判是不是纯数值
    switch (nType) {
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:  // 20261031 ZJH 各种整数
    case QMetaType::Double: case QMetaType::Float: case QMetaType::Short: case QMetaType::UShort:    // 20261031 ZJH 浮点与短整数
        return true;   // 数值
    default:           // 20261031 ZJH 其余类型（含布尔、文字）
        return false;  // 其余
    }
}

// 20260927 ZJH 条件源的值能不能读成数：Bool 读成 1 / 0（「找到没有」与 1 比），数值直接读，文字按 toDouble 试
bool numberOf(const QVariant& v, double* pd) {
    if (v.typeId() == QMetaType::Bool) { *pd = v.toBool() ? 1.0 : 0.0; return true; }  // 20261031 ZJH 布尔读成 1 / 0
    bool bOk = false;  // 20261031 ZJH 转换成不成
    // 20261031 ZJH 数值类型直接取，其余按去空白的文字试转
    *pd = isNumericType(v.typeId()) ? v.toDouble(&bOk) : v.toString().trimmed().toDouble(&bOk);
    return bOk;   // 读不成数：按文字比
}

// 20260927 ZJH 条件源的值是真是假：Bool 取本值、数非 0 为真；文字只认 true / false / 1 / 0（不分大小写）——
// 别的文字（模板名「正面」）一律读不出真假，交给调用方报「请用等于」，不按 QVariant::toBool「非空即真」糊过去
bool truthOf(const QVariant& v, bool* pb) {
    if (v.typeId() == QMetaType::Bool) { *pb = v.toBool(); return true; }  // 20261031 ZJH 布尔取本值
    if (isNumericType(v.typeId())) { *pb = v.toDouble() != 0.0; return true; }  // 20261031 ZJH 数值非 0 为真
    const QString s = v.toString().trimmed().toLower();                    // 20261031 ZJH 文字去空白、转小写再认
    if (s == QLatin1String("true") || s == QLatin1String("1")) { *pb = true; return true; }  // 20261031 ZJH 认作真的两种写法
    if (s == QLatin1String("false") || s == QLatin1String("0")) { *pb = false; return true; }  // 20261031 ZJH 认作假的两种写法
    return false;   // 读不出真假
}
}   // namespace

// 20261031 ZJH 本节点输出的两个字段
QVector<abi::FieldDesc> ConditionTool::outputFields() const {
    // 20260927 ZJH branch 是保留字段名（CheckItem.h）：引擎只认条件节点的这一个；sourceText 给界面写「读到 X」
    return {field(abi::kFieldBranch, "放行", QMetaType::Bool), field("sourceText", "读到的值", QMetaType::QString)};
}

// 20261031 ZJH 每帧运行：按所选写法判条件源，写出放行与否。配置不对返回配置错、不放行
abi::ToolStatus ConditionTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧结果表：读上游、写本节点
    // 20260927 ZJH 先写保守值：不放行、没读到——下面任何一条提前返回都不会留下「放行」（单跑沿用上一轮的表时尤其要紧）
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldBranch), {false});
    table.setScalar(ctx.strNode, QStringLiteral("sourceText"), {QString()});  // 20261031 ZJH 读到的值先清空
    const ConditionOp op = m_params.op();  // 20261031 ZJH 本节点选的写法
    if (op == ConditionOp::Always) {   // 总是执行（缺省）：不看条件源，放行
        table.setScalar(ctx.strNode, QLatin1String(abi::kFieldBranch), {true});  // 20261031 ZJH 改写为放行
        return abi::ToolStatus::Ok;    // 20261031 ZJH 正常结束
    }
    const QString& strSource = m_params.source();                     // 20261031 ZJH 条件源「节点.字段」
    const qsizetype nDot = strSource.lastIndexOf(QLatin1Char('.'));   // 字段名不含点：最后一个点左边是节点名
    // 20261031 ZJH 空、没有点、点在开头或末尾，都算没选条件源
    if (strSource.isEmpty() || nDot <= 0 || nDot == strSource.size() - 1) {
        // 20261031 ZJH 报没选条件源，并提示正确写法
        ctx.strError = QCoreApplication::translate("ConditionTool", "没选条件源（要写成「节点.字段」，例如「形状匹配.templateName」）");
        return abi::ToolStatus::ConfigError;   // 不放行（上面已写）
    }
    // 20261031 ZJH 等于 / 不等于两种写法必须有比较值
    if ((op == ConditionOp::Equals || op == ConditionOp::NotEquals) && m_params.value().isEmpty()) {
        // 20260927 ZJH 比较值没填：「不等于（空）」对任何非空值都成立，会悄悄每件放行——报出来，不替用户猜
        ctx.strError = QCoreApplication::translate("ConditionTool", "比较值没填");
        return abi::ToolStatus::ConfigError;  // 20261031 ZJH 配置错，不放行
    }
    // 20260927 ZJH 条件源节点这一件没跑成 / 被跳过时，引擎根本不会跑到这里（它替条件关门，FlowEngine）；
    // 走到这里还缺键，就是字段名写错了、或那个节点不输出这个字段——配置错
    if (!table.hasScalar(strSource)) {
        // 20261031 ZJH 报字段不存在，点名条件源与它所在的节点
        ctx.strError = QCoreApplication::translate("ConditionTool", "条件源「%1」这一件没有值——字段名写错了，或者「%2」不输出这个字段").arg(strSource, strSource.left(nDot));
        return abi::ToolStatus::ConfigError;         // 20261031 ZJH 配置错，不放行
    }
    const QVariantList lst = table.scalar(strSource);  // 20261031 ZJH 条件源这一件的全部值
    if (lst.isEmpty()) return abi::ToolStatus::Ok;   // 多值字段这一件一个值都没有（例如一个斑点都没找到）：没得比，静默不放行
    const int nIndex = m_params.index();             // 第几个值（1 起，规格已钳位 ≥1）
    // 20261031 ZJH 要的序号超出这一件值的个数
    if (nIndex > lst.size()) {
        // 20261031 ZJH 报只有几个值、取不到第几个
        ctx.strError = QCoreApplication::translate("ConditionTool", "条件源「%1」这一件只有 %2 个值，取不到第 %3 个").arg(strSource).arg(lst.size()).arg(nIndex);
        return abi::ToolStatus::ConfigError;         // 20261031 ZJH 配置错，不放行
    }
    const QVariant v = lst.at(nIndex - 1);           // 20261031 ZJH 取第「nIndex」个（换成 0 起下标）
    const QString strText = v.toString().trimmed();  // 20261031 ZJH 去空白的文字形式，比较与显示都用它
    table.setScalar(ctx.strNode, QStringLiteral("sourceText"), {strText});  // 20261031 ZJH 写给界面显示「读到 X」
    // 20260927 ZJH 空文本静默不放行：形状匹配没找到时模板名是空串——「不等于 正面」若因此放行，就会在单位基准上量出一片红
    if (strText.isEmpty()) return abi::ToolStatus::Ok;
    // 20261029 ZJH 全仓审核 A5 第 9 条：数值型源值是 NaN / ±Inf（这一件没量到，例如「斑点.areaMax」「找圆.diameter」）与空文本同一类——
    // 静默不放行。原先 toString() 得 "nan" 非空、绕过上一条：「为真」里 NaN != 0 为真、「不等于 X」里 |NaN − X| 的比较为假，两档都放行
    if (isNumericType(v.typeId()) && !std::isfinite(v.toDouble())) return abi::ToolStatus::Ok;   // 20261029 ZJH 保守值（不放行）开头已写
    bool bPass = false;   // 放不放行
    // 20261031 ZJH 按写法判放不放行
    switch (op) {
    case ConditionOp::IsTrue:  // 20261031 ZJH 为真时执行
    case ConditionOp::IsFalse: {  // 20261031 ZJH 为假时执行（与上一档共用一段）
        bool bValue = false;      // 20261031 ZJH 条件源读出的真假
        // 20261031 ZJH 读不出真假（例如模板名这类文字）
        if (!truthOf(v, &bValue)) {
            // 20261031 ZJH 报值不是真假，提示改用等于
            ctx.strError = QCoreApplication::translate("ConditionTool", "条件源的值「%1」不是真 / 假——文字请用「等于」比较").arg(strText);
            return abi::ToolStatus::ConfigError;  // 20261031 ZJH 配置错，不放行
        }
        bPass = op == ConditionOp::IsTrue ? bValue : !bValue;  // 20261031 ZJH 为真档取原值，为假档取反
        break;
    }
    case ConditionOp::Equals:  // 20261031 ZJH 等于比较值时执行
    case ConditionOp::NotEquals: {  // 20261031 ZJH 不等于时执行（与上一档共用一段）
        double dLeft = 0.0, dRight = 0.0;                    // 20261031 ZJH 左边是条件源，右边是比较值
        bool bOk = false;           // 20261031 ZJH 比较值能否读成数
        dRight = m_params.value().toDouble(&bOk);            // 20261031 ZJH 比较值按数试转
        const bool bAsNumber = bOk && numberOf(v, &dLeft);   // 两边都是数：按数比（1 与 1.0 相等）
        // 20261031 ZJH 按数比用相对容差 1e-9，量级不足 1 时按 1 算，免得浮点误差判成不等
        const bool bEqual = bAsNumber ? std::abs(dLeft - dRight) <= 1e-9 * std::max({1.0, std::abs(dLeft), std::abs(dRight)})
                                      : strText == m_params.value();   // 否则按去空白的文字比，区分大小写
        bPass = op == ConditionOp::Equals ? bEqual : !bEqual;          // 20261031 ZJH 等于档取原值，不等于档取反
        break;
    }
    case ConditionOp::Always:  // 20261031 ZJH 总是执行
        bPass = true;   // 上面已经返回，这里只为 switch 完整
        break;
    }
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldBranch), {bPass});  // 20261031 ZJH 写出最终的放行与否
    return abi::ToolStatus::Ok;  // 20261031 ZJH 正常结束（不放行也是 Ok）
}
}
