#include "CalcRules.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSet>
#include <QStringList>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::calc {

// 20260929 ZJH P5e-1：原 CalcParams::parseRules 原样搬来（原因的写法逐字不变），另给每处毛病记一份结构化的（在哪一栏、表达式第几行第几列）
bool parseRules(const QString& strJson, QVector<CalcRule>* pRules, QString* pErr) {
    pRules->clear();                // 20261031 ZJH 先清空输出，失败时也不留旧规则
    const QString s = strJson.trimmed();  // 20261031 ZJH 去掉首尾空白再判
    if (s.isEmpty()) return true;   // 空 = 没有规则
    QJsonParseError pe;             // 20261031 ZJH JSON 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(s.toUtf8(), &pe);  // 20261031 ZJH 按 UTF-8 解析整段规则
    if (pe.error != QJsonParseError::NoError) {   // 整段不是 JSON：拆不成条
        if (pErr) *pErr = QCoreApplication::translate("CalcRules", "规则不是合法的 JSON：%1（第 %2 个字符附近）").arg(pe.errorString()).arg(pe.offset);  // 20261031 ZJH 说明哪里不是合法 JSON
        return false;       // 20261031 ZJH 整段解析失败
    }
    if (!doc.isArray()) {   // 是 JSON 但不是数组
        if (pErr) *pErr = QCoreApplication::translate("CalcRules", "规则要写成 JSON 数组：[ {\"name\": …, \"expr\": …}, … ]");  // 20261031 ZJH 说明要写成数组
        return false;       // 20261031 ZJH 整段格式不对
    }
    const QJsonArray arr = doc.array();  // 20261031 ZJH 规则数组
    QSet<QString> setNames;   // 查重
    // 20261031 ZJH 逐条解析规则，坏的一条也照样放进输出，带着原因
    for (int i = 0; i < arr.size(); ++i) {
        CalcRule r;           // 20261031 ZJH 本条解析结果
        const QString strWhere = QCoreApplication::translate("CalcRules", "第 %1 条规则").arg(i + 1);  // 20261031 ZJH 「第 N 条规则」，拼原因用
        QStringList lstWhy;   // 这一条的毛病（可能不止一处，一次说全）
        // 20260929 ZJH 记一处毛病：结构化的那份（vecIssues：规则表标栏、放光标）与连成一句的那份（strError）同时记
        const auto addIssue = [&r, &lstWhy](RuleField field, const QString& strText, int nLine = 0, int nCol = 0) {
            RuleIssue is;     // 20261031 ZJH 一处毛病
            is.field = field;  // 20261031 ZJH 在哪一栏
            is.strText = strText;  // 20261031 ZJH 原因文字
            is.nLine = nLine;      // 20261031 ZJH 表达式出错的行（不是表达式的毛病为 0）
            is.nCol = nCol;        // 20261031 ZJH 表达式出错的列
            r.vecIssues.push_back(is);  // 20261031 ZJH 结构化的那份
            lstWhy << strText;          // 20261031 ZJH 连成一句的那份
        };
        if (!arr.at(i).isObject()) {   // 这一条不是 { … }：整条记一处
            addIssue(RuleField::Whole, QCoreApplication::translate("CalcRules", "要写成 {\"name\": …, \"expr\": …}"));    // 20261031 ZJH 整条记一处毛病
            r.strError = QCoreApplication::translate("CalcRules", "%1要写成 {\"name\": …, \"expr\": …}").arg(strWhere);   // 20260930 ZJH P6h：位置与句子拼成一句（英文要加冒号）
            pRules->push_back(r);      // 20261031 ZJH 坏的一条也放进去，规则表照样显示它
            continue;
        }
        const QJsonObject o = arr.at(i).toObject();  // 20261031 ZJH 本条规则的 JSON 对象
        r.strName = o.value(QStringLiteral("name")).toString().trimmed();  // 20261031 ZJH 名字，去首尾空白
        r.strExpr = o.value(QStringLiteral("expr")).toString();            // 20261031 ZJH 表达式原文
        r.strUnit = o.value(QStringLiteral("unit")).toString();            // 20261031 ZJH 结果单位
        if (r.strName.isEmpty()) addIssue(RuleField::Name, QCoreApplication::translate("CalcRules", "缺名字（name）"));  // 20261031 ZJH 名字为空：记一处毛病
        else if (setNames.contains(r.strName)) addIssue(RuleField::Name, QCoreApplication::translate("CalcRules", "名字「%1」与前面的重复").arg(r.strName));  // 20261031 ZJH 名字与前面的重复：记一处毛病
        setNames.insert(r.strName);  // 20261031 ZJH 记下名字，后面查重用
        const QString strLevel = o.value(QStringLiteral("level")).toString(QStringLiteral("NG"));                   // 20261031 ZJH 级别，缺键当 NG
        if (strLevel == QLatin1String("Warn")) r.bWarn = true;  // 20261031 ZJH Warn = 只提示，不进节点结论
        else if (strLevel != QLatin1String("NG")) addIssue(RuleField::Level, QCoreApplication::translate("CalcRules", "级别只认 NG / Warn（写的是「%1」）").arg(strLevel));  // 20261031 ZJH 别的写法不认
        if (o.contains(QStringLiteral("min"))) {                // 20261031 ZJH 写了下限才看
            if (o.value(QStringLiteral("min")).isDouble()) r.dMin = o.value(QStringLiteral("min")).toDouble();  // 20261031 ZJH 是数就取，否则记毛病
            else addIssue(RuleField::Min, QCoreApplication::translate("CalcRules", "下限（min）要是数"));              // 20261031 ZJH 下限不是数
        }
        if (o.contains(QStringLiteral("max"))) {  // 20261031 ZJH 写了上限才看
            if (o.value(QStringLiteral("max")).isDouble()) r.dMax = o.value(QStringLiteral("max")).toDouble();  // 20261031 ZJH 是数就取，否则记毛病
            else addIssue(RuleField::Max, QCoreApplication::translate("CalcRules", "上限（max）要是数"));              // 20261031 ZJH 上限不是数
        }
        if (r.dMin > r.dMax) addIssue(RuleField::Min, QCoreApplication::translate("CalcRules", "下限 %1 大于上限 %2").arg(r.dMin).arg(r.dMax));  // 20261031 ZJH 下限比上限大：记在下限那一栏
        if (r.strExpr.trimmed().isEmpty()) {  // 20261031 ZJH 表达式为空：记一处毛病
            addIssue(RuleField::Expr, QCoreApplication::translate("CalcRules", "缺表达式（expr）"));  // 20261031 ZJH 缺表达式
        } else {  // 20261031 ZJH 有表达式：编译它
            expr::Error e;                    // 20261031 ZJH 编译错误（行列与原因）
            r.pProg = expr::compile(r.strExpr, &e);  // 20261031 ZJH 编译，失败返回空
            if (!r.pProg) addIssue(RuleField::Expr, QCoreApplication::translate("CalcRules", "表达式%1").arg(e.toString()), e.nLine, e.nCol);   // 「表达式第 L 行第 C 列：……」
        }
        if (!lstWhy.isEmpty()) {                     // 20261031 ZJH 有毛病才拼成一句总原因
            r.strError = QCoreApplication::translate("CalcRules", "%1%2：%3").arg(strWhere, r.strName.isEmpty() ? QString() : QCoreApplication::translate("CalcRules", "「%1」").arg(r.strName),  // 20261031 ZJH 「第 N 条规则「名字」：原因一；原因二」
                                                      lstWhy.join(QCoreApplication::translate("CalcRules", "；")));
            r.pProg.reset();   // 写错的这条不跑
        }
        pRules->push_back(r);  // 20261031 ZJH 收下这一条（好坏都收）
    }
    return true;               // 20261031 ZJH 整段格式对就返回真，单条毛病记在各条里
}

}
