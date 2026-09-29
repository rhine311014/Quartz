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
    static const QStringList s_lst{QStringLiteral("name"), QStringLiteral("expr"), QStringLiteral("min"), QStringLiteral("max"),
                                   QStringLiteral("level"), QStringLiteral("unit")};
    return s_lst;
}

// 20260929 ZJH 上下限的 JSON 值 → 格子里的文字：数写数（12 位有效数字，够现场的精度且不出 0.30000000000000004）；不限的哨兵写空；
// 不是数的（手写原文里写成了文字）原样照抄，检查那头报「要是数」
QString limitText(const QJsonValue& v, bool bLower) {
    if (v.isUndefined() || v.isNull()) return QString();
    if (!v.isDouble()) return v.toVariant().toString();
    const double d = v.toDouble();
    if (bLower ? d <= -1e9 : d >= 1e9) return QString();   // 哨兵 = 不限
    return QString::number(d, 'g', 12);
}

// 20260929 ZJH 格子里的上下限文字 → JSON 值：空不写（返回 Undefined）；是数写数；不是数原样写文字（解析那头报）
QJsonValue limitValue(const QString& strText) {
    const QString s = strText.trimmed();
    if (s.isEmpty()) return QJsonValue(QJsonValue::Undefined);
    bool bOk = false;
    const double d = s.toDouble(&bOk);
    if (bOk && std::isfinite(d)) return QJsonValue(d);
    return QJsonValue(s);
}

// 20260929 ZJH 解析给的毛病栏 → 表格的栏
int columnOf(calc::RuleField field) {
    switch (field) {
    case calc::RuleField::Whole: return kRuleColName;
    case calc::RuleField::Name:  return kRuleColName;
    case calc::RuleField::Level: return kRuleColLevel;
    case calc::RuleField::Min:   return kRuleColMin;
    case calc::RuleField::Max:   return kRuleColMax;
    case calc::RuleField::Expr:  return kRuleColExpr;
    }
    return kRuleColName;   // 枚举已全覆盖；这一句堵 C4715（不用 default，保留「漏枚举值编译器照样警告」的安全网）
}

}   // namespace

bool rowsFromJson(const QString& strJson, QVector<RuleRow>* pRows, QString* pErr) {
    pRows->clear();
    const QString s = strJson.trimmed();
    if (s.isEmpty()) return true;   // 空 = 没有规则
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(s.toUtf8(), &pe);
    if (pe.error != QJsonParseError::NoError) {   // 整段不是 JSON
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::CalcRulesTable", "规则原文不是合法的 JSON：%1（第 %2 个字符附近）").arg(pe.errorString()).arg(pe.offset);
        return false;
    }
    if (!doc.isArray()) {   // 不是数组
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::CalcRulesTable", "规则原文要写成 JSON 数组：[ {\"name\": …, \"expr\": …}, … ]");
        return false;
    }
    const QJsonArray arr = doc.array();
    QVector<RuleRow> vecRows;   // 全部拆得开才交出去（拆一半就交会让规则页显示半张表）
    for (int i = 0; i < arr.size(); ++i) {
        const QString strWhere = QCoreApplication::translate("quartz::ui::CalcRulesTable", "第 %1 条规则").arg(i + 1);
        if (!arr.at(i).isObject()) {   // 不是 { … }：表格没有地方放它
            if (pErr) *pErr = strWhere + QCoreApplication::translate("quartz::ui::CalcRulesTable", "不是 { … } 对象，表格装不下：在原文里改");
            return false;
        }
        const QJsonObject o = arr.at(i).toObject();
        // 名字 / 表达式 / 单位有但不是文字：表格只收文字，转了就丢了原样
        for (const char* szKey : {"name", "expr", "unit"}) {
            const QJsonValue v = o.value(QLatin1String(szKey));
            if (!v.isUndefined() && !v.isString()) {
                if (pErr) *pErr = strWhere + QCoreApplication::translate("quartz::ui::CalcRulesTable", "的 %1 不是文字，表格装不下：在原文里改").arg(QLatin1String(szKey));
                return false;
            }
        }
        const QString strLevel = o.value(QStringLiteral("level")).toString(QStringLiteral("NG"));
        if (strLevel != QLatin1String("NG") && strLevel != QLatin1String("Warn")) {   // 级别拼错：下拉只有 NG / 提示，照表格存会悄悄改成 NG
            if (pErr) *pErr = strWhere + QCoreApplication::translate("quartz::ui::CalcRulesTable", "的级别「%1」只认 NG / Warn：在原文里改").arg(strLevel);
            return false;
        }
        RuleRow row;
        row.strName = o.value(QStringLiteral("name")).toString();
        row.strExpr = o.value(QStringLiteral("expr")).toString();
        row.strMin = limitText(o.value(QStringLiteral("min")), true);
        row.strMax = limitText(o.value(QStringLiteral("max")), false);
        row.bWarn = strLevel == QLatin1String("Warn");
        row.strUnit = o.value(QStringLiteral("unit")).toString();
        for (auto it = o.begin(); it != o.end(); ++it) {   // 没认得的键原样带回（裁定 P5-s）
            if (!knownKeys().contains(it.key())) row.objRest.insert(it.key(), it.value());
        }
        vecRows.push_back(row);
    }
    *pRows = vecRows;
    return true;
}

QString rowsToJson(const QVector<RuleRow>& vecRows) {
    if (vecRows.isEmpty()) return QStringLiteral("[]");   // 空表写成紧凑的空数组（缩进排版会写成两行）
    QJsonArray arr;
    for (const RuleRow& row : vecRows) {
        QJsonObject o = row.objRest;   // 没认得的键先放（原样带回）
        o.insert(QStringLiteral("name"), row.strName);
        o.insert(QStringLiteral("expr"), row.strExpr);
        const QJsonValue vMin = limitValue(row.strMin);
        const QJsonValue vMax = limitValue(row.strMax);
        if (vMin.isUndefined()) o.remove(QStringLiteral("min")); else o.insert(QStringLiteral("min"), vMin);
        if (vMax.isUndefined()) o.remove(QStringLiteral("max")); else o.insert(QStringLiteral("max"), vMax);
        if (row.bWarn) o.insert(QStringLiteral("level"), QStringLiteral("Warn")); else o.remove(QStringLiteral("level"));   // NG 是缺省，不写
        if (row.strUnit.isEmpty()) o.remove(QStringLiteral("unit")); else o.insert(QStringLiteral("unit"), row.strUnit);
        arr.append(o);
    }
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Indented)).trimmed();
}

QVector<RowCheck> checkRows(const QVector<RuleRow>& vecRows) {
    QVector<RowCheck> vecOut(vecRows.size());
    QVector<calc::CalcRule> vecRules;
    QString strErr;
    // 行转出来的一定是 JSON 数组、一行一条；拆不开（不该发生）就整张表记在第一行，免得当成全对写回去
    if (!calc::parseRules(rowsToJson(vecRows), &vecRules, &strErr) || vecRules.size() != vecRows.size()) {
        if (!vecOut.isEmpty()) {
            vecOut[0].vecColumns = {kRuleColName};
            vecOut[0].strText = strErr.isEmpty() ? QCoreApplication::translate("quartz::ui::CalcRulesTable", "规则表转不成规则（内部错误）") : strErr;
        }
        return vecOut;
    }
    for (int i = 0; i < vecRules.size(); ++i) {
        const calc::CalcRule& rule = vecRules[i];
        if (rule.vecIssues.isEmpty()) continue;   // 这一行没毛病
        RowCheck& c = vecOut[i];
        c.strText = rule.strError;   // 与计算节点运行时报的同一句
        for (const calc::RuleIssue& is : rule.vecIssues) {
            const int nCol = columnOf(is.field);
            if (!c.vecColumns.contains(nCol)) c.vecColumns << nCol;
            if (is.field == calc::RuleField::Expr && is.nLine > 0 && c.nExprPos < 0) c.nExprPos = exprOffset(vecRows[i].strExpr, is.nLine, is.nCol);
        }
    }
    return vecOut;
}

bool allRowsOk(const QVector<RowCheck>& vecChecks) {
    return std::all_of(vecChecks.cbegin(), vecChecks.cend(), [](const RowCheck& c) { return c.ok(); });
}

int exprOffset(const QString& strExpr, int nLine, int nCol) {
    int nLineNow = 1;        // 当前在第几行
    int nLineStart = 0;      // 当前行从哪个下标起
    for (int i = 0; i < strExpr.size() && nLineNow < nLine; ++i) {   // 找到第 nLine 行的起点
        if (strExpr.at(i) == QLatin1Char('\n')) {
            ++nLineNow;
            nLineStart = i + 1;
        }
    }
    const int nPos = nLineStart + std::max(0, nCol - 1);
    return std::min(nPos, static_cast<int>(strExpr.size()));   // 越界夹到末尾
}

QString insertReference(const QString& strExpr, int nCursor, const QString& strNode, const QString& strField, int* pNewCursor) {
    const QString strRef = QStringLiteral("{%1.%2}").arg(strNode, strField);
    const int nAt = std::clamp(nCursor, 0, static_cast<int>(strExpr.size()));   // 光标越界先夹到两端
    if (pNewCursor) *pNewCursor = nAt + static_cast<int>(strRef.size());
    return strExpr.left(nAt) + strRef + strExpr.mid(nAt);
}

QString ruleItemName(const RuleRow& row, int nIndex) {
    const QString strName = row.strName.trimmed();
    return strName.isEmpty() ? QStringLiteral("规则%1").arg(nIndex + 1) : strName;   // 与计算节点起的名同一写法（检查项名是键，不随界面语言变：i18n: skip）
}

QVector<RuleTrialCell> trialCells(const QVector<RuleRow>& vecRows, const QString& strNode, const QHash<QString, QVariantList>& mapScalars) {
    QVector<RuleTrialCell> vecOut(vecRows.size());
    const QString strItemsKey = strNode + QLatin1Char('.') + QLatin1String(abi::kFieldItems);
    const bool bRan = mapScalars.contains(strItemsKey);   // 上一轮有没有本节点的结果
    const QVector<abi::CheckItem> vecItems = abi::checkItemsFromList(mapScalars.value(strItemsKey));
    for (int i = 0; i < vecRows.size(); ++i) {
        RuleTrialCell& c = vecOut[i];
        c.strValue = QStringLiteral("—");
        c.strVerdict = QStringLiteral("—");
        if (!bRan) continue;   // 没跑过
        const QString strName = ruleItemName(vecRows[i], i);
        const abi::CheckItem* pItem = nullptr;   // 这一条出的检查项
        for (const abi::CheckItem& ci : vecItems) {
            if (ci.strName == strName) { pItem = &ci; break; }
        }
        if (!pItem) {   // 跑了、没有这一条：引用的节点这一件没走到
            c.strVerdict = QCoreApplication::translate("quartz::ui::CalcRulesTable", "不适用");
            continue;
        }
        if (!std::isnan(pItem->dValue)) {
            c.strValue = QString::number(pItem->dValue, 'g', 6);
            if (!pItem->strUnit.isEmpty()) c.strValue += QLatin1Char(' ') + pItem->strUnit;
        }
        if (!pItem->bOk) {            // NG 压过提示
            c.strVerdict = QStringLiteral("NG");
            c.nTone = 2;
        } else if (pItem->bWarn) {
            c.strVerdict = QCoreApplication::translate("quartz::ui::CalcRulesTable", "提示");
            c.nTone = 3;
        } else {
            c.strVerdict = QStringLiteral("OK");
            c.nTone = 1;
        }
        c.strTip = pItem->strNote;
    }
    return vecOut;
}

bool setRuleLimits(const QString& strJson, const QString& strItemName, double dMin, double dMax, QString* pOutJson, QString* pErr) {
    QVector<RuleRow> vecRows;
    if (!rowsFromJson(strJson, &vecRows, pErr)) return false;   // 原文坏了：不动
    for (int i = 0; i < vecRows.size(); ++i) {
        if (ruleItemName(vecRows[i], i) != strItemName) continue;
        vecRows[i].strMin = abi::CheckItem::unlimited(dMin) ? QString() : QString::number(dMin, 'g', 12);   // ±1e9 哨兵 = 不限
        vecRows[i].strMax = abi::CheckItem::unlimited(dMax) ? QString() : QString::number(dMax, 'g', 12);
        if (pOutJson) *pOutJson = rowsToJson(vecRows);
        return true;
    }
    if (pErr) *pErr = QCoreApplication::translate("quartz::ui::CalcRulesTable", "规则里没有「%1」这一条").arg(strItemName);
    return false;
}

}
