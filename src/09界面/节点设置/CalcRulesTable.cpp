#include "CalcRulesTable.h"
#include "CalcRules.h"   // 20260929 ZJH 与计算节点同一份解析（裁定 P5-r）
#include "CheckItem.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {

// 20260929 ZJH 规则里认得的六个键；别的键进 objRest 原样带回
const QStringList& knownKeys() {
    // 20261031 ZJH 认得的六个键，只建一次
    static const QStringList s_lst{QStringLiteral("name"), QStringLiteral("expr"), QStringLiteral("min"), QStringLiteral("max"),
                                   QStringLiteral("level"), QStringLiteral("unit")};
    return s_lst;  // 20261031 ZJH 返回这张键名表
}

// 20260929 ZJH 上下限的 JSON 值 → 格子里的文字：数写数（12 位有效数字，够现场的精度且不出 0.30000000000000004）；不限的哨兵写空；
// 不是数的（手写原文里写成了文字）原样照抄，检查那头报「要是数」
QString limitText(const QJsonValue& v, bool bLower) {
    if (v.isUndefined() || v.isNull()) return QString();   // 20261031 ZJH 没写或写成空：不限，格子留空
    if (!v.isDouble()) return v.toVariant().toString();    // 20261031 ZJH 不是数：原样转成文字，由检查那头报错
    const double d = v.toDouble();  // 20261031 ZJH 取出数值
    if (bLower ? d <= -1e9 : d >= 1e9) return QString();   // 哨兵 = 不限
    return QString::number(d, 'g', 12);                    // 20261031 ZJH 是数：按 12 位有效数字写
}

// 20260929 ZJH 格子里的上下限文字 → JSON 值：空不写（返回 Undefined）；是数写数；不是数原样写文字（解析那头报）
QJsonValue limitValue(const QString& strText) {
    const QString s = strText.trimmed();  // 20261031 ZJH 去掉首尾空白
    if (s.isEmpty()) return QJsonValue(QJsonValue::Undefined);  // 20261031 ZJH 空：不写这个键
    bool bOk = false;                     // 20261031 ZJH 能否转成数
    const double d = s.toDouble(&bOk);    // 20261031 ZJH 试着转成数
    if (bOk && std::isfinite(d)) return QJsonValue(d);          // 20261031 ZJH 是有限数就写成数
    return QJsonValue(s);                 // 20261031 ZJH 不是数：原样写成文字
}

// 20260929 ZJH 解析给的毛病栏 → 表格的栏
int columnOf(calc::RuleField field) {
    switch (field) {  // 20261031 ZJH 按毛病所在的栏分派
    // 20261031 ZJH 整条有毛病：标在名称栏
    case calc::RuleField::Whole: return kRuleColName;
    // 20261031 ZJH 名称有毛病：名称栏
    case calc::RuleField::Name:  return kRuleColName;
    // 20261031 ZJH 级别有毛病：级别栏
    case calc::RuleField::Level: return kRuleColLevel;
    // 20261031 ZJH 下限有毛病：下限栏
    case calc::RuleField::Min:   return kRuleColMin;
    // 20261031 ZJH 上限有毛病：上限栏
    case calc::RuleField::Max:   return kRuleColMax;
    // 20261031 ZJH 表达式有毛病：表达式栏
    case calc::RuleField::Expr:  return kRuleColExpr;
    }
    return kRuleColName;   // 枚举已全覆盖；这一句堵 C4715（不用 default，保留「漏枚举值编译器照样警告」的安全网）
}

}   // namespace

// 20261031 ZJH 规则原文拆成表格行：拆不开或表格装不下就返回假并说明，全部拆得开才交出去
bool rowsFromJson(const QString& strJson, QVector<RuleRow>* pRows, QString* pErr) {
    pRows->clear();                 // 20261031 ZJH 先清空输出
    const QString s = strJson.trimmed();  // 20261031 ZJH 去掉首尾空白
    if (s.isEmpty()) return true;   // 空 = 没有规则
    QJsonParseError pe;             // 20261031 ZJH JSON 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(s.toUtf8(), &pe);  // 20261031 ZJH 解析整段原文
    if (pe.error != QJsonParseError::NoError) {   // 整段不是 JSON
        // 20261031 ZJH 说明错在哪里与大致位置
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::CalcRulesTable", "规则原文不是合法的 JSON：%1（第 %2 个字符附近）").arg(pe.errorString()).arg(pe.offset);
        return false;       // 20261031 ZJH 拆不开
    }
    if (!doc.isArray()) {   // 不是数组
        // 20261031 ZJH 说明要写成数组
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::CalcRulesTable", "规则原文要写成 JSON 数组：[ {\"name\": …, \"expr\": …}, … ]");
        return false;       // 20261031 ZJH 拆不开
    }
    const QJsonArray arr = doc.array();  // 20261031 ZJH 规则数组
    QVector<RuleRow> vecRows;   // 全部拆得开才交出去（拆一半就交会让规则页显示半张表）
    for (int i = 0; i < arr.size(); ++i) {  // 20261031 ZJH 逐条拆
        const QString strWhere = QCoreApplication::translate("quartz::ui::CalcRulesTable", "第 %1 条规则").arg(i + 1);  // 20261031 ZJH 这一条的位置说法，报错时用
        if (!arr.at(i).isObject()) {   // 不是 { … }：表格没有地方放它
            // 20261031 ZJH 说明这一条不是对象，只能在原文里改
            if (pErr) *pErr = strWhere + QCoreApplication::translate("quartz::ui::CalcRulesTable", "不是 { … } 对象，表格装不下：在原文里改");
            return false;              // 20261031 ZJH 表格装不下
        }
        const QJsonObject o = arr.at(i).toObject();  // 20261031 ZJH 这一条的对象
        // 名字 / 表达式 / 单位有但不是文字：表格只收文字，转了就丢了原样
        for (const char* szKey : {"name", "expr", "unit"}) {
            const QJsonValue v = o.value(QLatin1String(szKey));  // 20261031 ZJH 取这个键的值
            if (!v.isUndefined() && !v.isString()) {             // 20261031 ZJH 有这个键但不是文字
                // 20261031 ZJH 说明是哪个键不是文字
                if (pErr) *pErr = strWhere + QCoreApplication::translate("quartz::ui::CalcRulesTable", "的 %1 不是文字，表格装不下：在原文里改").arg(QLatin1String(szKey));
                return false;  // 20261031 ZJH 表格装不下
            }
        }
        const QString strLevel = o.value(QStringLiteral("level")).toString(QStringLiteral("NG"));  // 20261031 ZJH 级别，缺省 NG
        if (strLevel != QLatin1String("NG") && strLevel != QLatin1String("Warn")) {   // 级别拼错：下拉只有 NG / 提示，照表格存会悄悄改成 NG
            // 20261031 ZJH 说明级别拼错，只认 NG 或 Warn
            if (pErr) *pErr = strWhere + QCoreApplication::translate("quartz::ui::CalcRulesTable", "的级别「%1」只认 NG / Warn：在原文里改").arg(strLevel);
            return false;  // 20261031 ZJH 表格装不下
        }
        RuleRow row;       // 20261031 ZJH 这一条对应的表格行
        row.strName = o.value(QStringLiteral("name")).toString();  // 20261031 ZJH 名称
        row.strExpr = o.value(QStringLiteral("expr")).toString();  // 20261031 ZJH 表达式原文
        row.strMin = limitText(o.value(QStringLiteral("min")), true);  // 20261031 ZJH 下限的格子文字
        row.strMax = limitText(o.value(QStringLiteral("max")), false);  // 20261031 ZJH 上限的格子文字
        row.bWarn = strLevel == QLatin1String("Warn");                  // 20261031 ZJH 级别是 Warn 就是提示
        row.strUnit = o.value(QStringLiteral("unit")).toString();       // 20261031 ZJH 单位
        for (auto it = o.begin(); it != o.end(); ++it) {   // 没认得的键原样带回（裁定 P5-s）
            if (!knownKeys().contains(it.key())) row.objRest.insert(it.key(), it.value());  // 20261031 ZJH 不在认得的键表里就原样收进带回区
        }
        vecRows.push_back(row);  // 20261031 ZJH 这一行收进结果
    }
    *pRows = vecRows;            // 20261031 ZJH 全部拆完才交出去
    return true;                 // 20261031 ZJH 拆成功
}

// 20261031 ZJH 表格行写回规则原文：缩进排版，缺省值与空值不写
QString rowsToJson(const QVector<RuleRow>& vecRows) {
    if (vecRows.isEmpty()) return QStringLiteral("[]");   // 空表写成紧凑的空数组（缩进排版会写成两行）
    QJsonArray arr;                    // 20261031 ZJH 规则数组
    for (const RuleRow& row : vecRows) {                  // 20261031 ZJH 逐行转成一条规则
        QJsonObject o = row.objRest;   // 没认得的键先放（原样带回）
        o.insert(QStringLiteral("name"), row.strName);    // 20261031 ZJH 名称
        o.insert(QStringLiteral("expr"), row.strExpr);    // 20261031 ZJH 表达式
        const QJsonValue vMin = limitValue(row.strMin);   // 20261031 ZJH 下限的 JSON 值
        const QJsonValue vMax = limitValue(row.strMax);   // 20261031 ZJH 上限的 JSON 值
        // 20261031 ZJH 下限空就删掉键，否则写入
        if (vMin.isUndefined()) o.remove(QStringLiteral("min")); else o.insert(QStringLiteral("min"), vMin);
        // 20261031 ZJH 上限空就删掉键，否则写入
        if (vMax.isUndefined()) o.remove(QStringLiteral("max")); else o.insert(QStringLiteral("max"), vMax);
        if (row.bWarn) o.insert(QStringLiteral("level"), QStringLiteral("Warn")); else o.remove(QStringLiteral("level"));   // NG 是缺省，不写
        // 20261031 ZJH 单位空就删掉键，否则写入
        if (row.strUnit.isEmpty()) o.remove(QStringLiteral("unit")); else o.insert(QStringLiteral("unit"), row.strUnit);
        arr.append(o);  // 20261031 ZJH 这一条收进数组
    }
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Indented)).trimmed();  // 20261031 ZJH 输出缩进排版的 JSON，去掉末尾换行
}

// 20261031 ZJH 逐行检查：整张表转成原文再按计算节点的解析拆一遍，每条的毛病映射回栏
QVector<RowCheck> checkRows(const QVector<RuleRow>& vecRows) {
    QVector<RowCheck> vecOut(vecRows.size());  // 20261031 ZJH 每行一个检查结果，缺省都没毛病
    QVector<calc::CalcRule> vecRules;          // 20261031 ZJH 解析出的规则
    QString strErr;  // 20261031 ZJH 解析的错误说明
    // 行转出来的一定是 JSON 数组、一行一条；拆不开（不该发生）就整张表记在第一行，免得当成全对写回去
    if (!calc::parseRules(rowsToJson(vecRows), &vecRules, &strErr) || vecRules.size() != vecRows.size()) {
        if (!vecOut.isEmpty()) {  // 20261031 ZJH 有行才能记
            vecOut[0].vecColumns = {kRuleColName};  // 20261031 ZJH 记在第一行的名称栏
            // 20261031 ZJH 有错误说明用它，没有就写内部错误
            vecOut[0].strText = strErr.isEmpty() ? QCoreApplication::translate("quartz::ui::CalcRulesTable", "规则表转不成规则（内部错误）") : strErr;
        }
        return vecOut;  // 20261031 ZJH 整张表都算有毛病
    }
    for (int i = 0; i < vecRules.size(); ++i) {   // 20261031 ZJH 逐条看解析结果
        const calc::CalcRule& rule = vecRules[i];  // 20261031 ZJH 第 i 条规则
        if (rule.vecIssues.isEmpty()) continue;   // 这一行没毛病
        RowCheck& c = vecOut[i];     // 20261031 ZJH 第 i 行的检查结果
        c.strText = rule.strError;   // 与计算节点运行时报的同一句
        for (const calc::RuleIssue& is : rule.vecIssues) {  // 20261031 ZJH 逐个毛病映射回栏
            const int nCol = columnOf(is.field);            // 20261031 ZJH 毛病所在的栏
            if (!c.vecColumns.contains(nCol)) c.vecColumns << nCol;  // 20261031 ZJH 同一栏不重复记
            // 20261031 ZJH 表达式栏的毛病带了行号，就换算成表达式里的下标，只记第一个
            if (is.field == calc::RuleField::Expr && is.nLine > 0 && c.nExprPos < 0) c.nExprPos = exprOffset(vecRows[i].strExpr, is.nLine, is.nCol);
        }
    }
    return vecOut;  // 20261031 ZJH 返回逐行检查结果
}

// 20261031 ZJH 整张表是否都没毛病
bool allRowsOk(const QVector<RowCheck>& vecChecks) {
    // 20261031 ZJH 每行都没毛病才算对
    return std::all_of(vecChecks.cbegin(), vecChecks.cend(), [](const RowCheck& c) { return c.ok(); });
}

// 20261031 ZJH 表达式第几行第几列换成下标，越界夹到末尾
int exprOffset(const QString& strExpr, int nLine, int nCol) {
    int nLineNow = 1;        // 当前在第几行
    int nLineStart = 0;      // 当前行从哪个下标起
    for (int i = 0; i < strExpr.size() && nLineNow < nLine; ++i) {   // 找到第 nLine 行的起点
        if (strExpr.at(i) == QLatin1Char('\n')) {                    // 20261031 ZJH 遇到换行
            ++nLineNow;      // 20261031 ZJH 行数加一
            nLineStart = i + 1;  // 20261031 ZJH 下一行从换行之后起
        }
    }
    const int nPos = nLineStart + std::max(0, nCol - 1);       // 20261031 ZJH 行起点加上列（列从 1 起）
    return std::min(nPos, static_cast<int>(strExpr.size()));   // 越界夹到末尾
}

// 20261031 ZJH 在光标处插入「节点.字段」引用，回写插入后的光标位置
QString insertReference(const QString& strExpr, int nCursor, const QString& strNode, const QString& strField, int* pNewCursor) {
    const QString strRef = QStringLiteral("{%1.%2}").arg(strNode, strField);    // 20261031 ZJH 拼出引用文字
    const int nAt = std::clamp(nCursor, 0, static_cast<int>(strExpr.size()));   // 光标越界先夹到两端
    if (pNewCursor) *pNewCursor = nAt + static_cast<int>(strRef.size());        // 20261031 ZJH 光标移到引用之后
    return strExpr.left(nAt) + strRef + strExpr.mid(nAt);                       // 20261031 ZJH 返回插入后的表达式
}

// 20261031 ZJH 这一行出的检查项名：有名字用名字，没有叫「规则k」
QString ruleItemName(const RuleRow& row, int nIndex) {
    const QString strName = row.strName.trimmed();  // 20261031 ZJH 去掉首尾空白的名字
    return strName.isEmpty() ? QStringLiteral("规则%1").arg(nIndex + 1) : strName;   // 与计算节点起的名同一写法（检查项名是键，不随界面语言变：i18n: skip）
}

// 20261031 ZJH 按上一轮本节点的检查项给每一行一格试算值与判定
QVector<RuleTrialCell> trialCells(const QVector<RuleRow>& vecRows, const QString& strNode, const QHash<QString, QVariantList>& mapScalars) {
    QVector<RuleTrialCell> vecOut(vecRows.size());        // 20261031 ZJH 每行一格
    // 20261031 ZJH 本节点检查项列表的结果键
    const QString strItemsKey = strNode + QLatin1Char('.') + QLatin1String(abi::kFieldItems);
    const bool bRan = mapScalars.contains(strItemsKey);   // 上一轮有没有本节点的结果
    // 20261031 ZJH 取出本节点上一轮的检查项
    const QVector<abi::CheckItem> vecItems = abi::checkItemsFromList(mapScalars.value(strItemsKey));
    for (int i = 0; i < vecRows.size(); ++i) {            // 20261031 ZJH 逐行填
        RuleTrialCell& c = vecOut[i];                     // 20261031 ZJH 第 i 行的格子
        c.strValue = QStringLiteral("—");                 // 20261031 ZJH 值缺省写「—」
        c.strVerdict = QStringLiteral("—");               // 20261031 ZJH 判定缺省写「—」
        if (!bRan) continue;   // 没跑过
        const QString strName = ruleItemName(vecRows[i], i);  // 20261031 ZJH 这一行出的检查项名
        const abi::CheckItem* pItem = nullptr;   // 这一条出的检查项
        for (const abi::CheckItem& ci : vecItems) {           // 20261031 ZJH 按名字找这一条的检查项
            if (ci.strName == strName) { pItem = &ci; break; }  // 20261031 ZJH 找到就记下并停
        }
        if (!pItem) {   // 跑了、没有这一条：引用的节点这一件没走到
            // 20261031 ZJH 写「不适用」
            c.strVerdict = QCoreApplication::translate("quartz::ui::CalcRulesTable", "不适用");
            continue;
        }
        if (!std::isnan(pItem->dValue)) {  // 20261031 ZJH 有值才写值
            c.strValue = QString::number(pItem->dValue, 'g', 6);  // 20261031 ZJH 值按 6 位有效数字
            if (!pItem->strUnit.isEmpty()) c.strValue += QLatin1Char(' ') + pItem->strUnit;  // 20261031 ZJH 有单位就补上
        }
        if (!pItem->bOk) {            // NG 压过提示
            c.strVerdict = QStringLiteral("NG");  // 20261031 ZJH 判定写 NG
            c.nTone = 2;              // 20261031 ZJH NG 的色调
        } else if (pItem->bWarn) {    // 20261031 ZJH 合格但标了提示
            // 20261031 ZJH 判定写「提示」
            c.strVerdict = QCoreApplication::translate("quartz::ui::CalcRulesTable", "提示");
            c.nTone = 3;              // 20261031 ZJH 提示的色调
        } else {                      // 20261031 ZJH 合格
            c.strVerdict = QStringLiteral("OK");  // 20261031 ZJH 判定写 OK
            c.nTone = 1;              // 20261031 ZJH OK 的色调
        }
        c.strTip = pItem->strNote;    // 20261031 ZJH 悬停说明取检查项的说明
    }
    return vecOut;                    // 20261031 ZJH 返回各行的试算格
}

// 20261031 ZJH 按检查项名改那条规则的上下限，回写新的原文
bool setRuleLimits(const QString& strJson, const QString& strItemName, double dMin, double dMax, QString* pOutJson, QString* pErr) {
    QVector<RuleRow> vecRows;  // 20261031 ZJH 拆成表格行
    if (!rowsFromJson(strJson, &vecRows, pErr)) return false;   // 原文坏了：不动
    for (int i = 0; i < vecRows.size(); ++i) {                  // 20261031 ZJH 按检查项名找那一条
        if (ruleItemName(vecRows[i], i) != strItemName) continue;  // 20261031 ZJH 名字对不上就跳过
        vecRows[i].strMin = abi::CheckItem::unlimited(dMin) ? QString() : QString::number(dMin, 'g', 12);   // ±1e9 哨兵 = 不限
        // 20261031 ZJH 上限：哨兵写空，否则按 12 位有效数字
        vecRows[i].strMax = abi::CheckItem::unlimited(dMax) ? QString() : QString::number(dMax, 'g', 12);
        if (pOutJson) *pOutJson = rowsToJson(vecRows);             // 20261031 ZJH 回写改过的原文
        return true;  // 20261031 ZJH 改成功
    }
    // 20261031 ZJH 说明规则里没有这一条
    if (pErr) *pErr = QCoreApplication::translate("quartz::ui::CalcRulesTable", "规则里没有「%1」这一条").arg(strItemName);
    return false;     // 20261031 ZJH 没找到
}

}
