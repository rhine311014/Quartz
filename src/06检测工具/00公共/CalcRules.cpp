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
    pRules->clear();
    const QString s = strJson.trimmed();
    if (s.isEmpty()) return true;   // 空 = 没有规则
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(s.toUtf8(), &pe);
    if (pe.error != QJsonParseError::NoError) {   // 整段不是 JSON：拆不成条
        if (pErr) *pErr = QCoreApplication::translate("CalcRules", "规则不是合法的 JSON：%1（第 %2 个字符附近）").arg(pe.errorString()).arg(pe.offset);
        return false;
    }
    if (!doc.isArray()) {   // 是 JSON 但不是数组
        if (pErr) *pErr = QCoreApplication::translate("CalcRules", "规则要写成 JSON 数组：[ {\"name\": …, \"expr\": …}, … ]");
        return false;
    }
    const QJsonArray arr = doc.array();
    QSet<QString> setNames;   // 查重
    for (int i = 0; i < arr.size(); ++i) {
        CalcRule r;
        const QString strWhere = QCoreApplication::translate("CalcRules", "第 %1 条规则").arg(i + 1);
        QStringList lstWhy;   // 这一条的毛病（可能不止一处，一次说全）
        // 20260929 ZJH 记一处毛病：结构化的那份（vecIssues：规则表标栏、放光标）与连成一句的那份（strError）同时记
        const auto addIssue = [&r, &lstWhy](RuleField field, const QString& strText, int nLine = 0, int nCol = 0) {
            RuleIssue is;
            is.field = field;
            is.strText = strText;
            is.nLine = nLine;
            is.nCol = nCol;
            r.vecIssues.push_back(is);
            lstWhy << strText;
        };
        if (!arr.at(i).isObject()) {   // 这一条不是 { … }：整条记一处
            addIssue(RuleField::Whole, QCoreApplication::translate("CalcRules", "要写成 {\"name\": …, \"expr\": …}"));
            r.strError = QCoreApplication::translate("CalcRules", "%1要写成 {\"name\": …, \"expr\": …}").arg(strWhere);   // 20260930 ZJH P6h：位置与句子拼成一句（英文要加冒号）
            pRules->push_back(r);
            continue;
        }
        const QJsonObject o = arr.at(i).toObject();
        r.strName = o.value(QStringLiteral("name")).toString().trimmed();
        r.strExpr = o.value(QStringLiteral("expr")).toString();
        r.strUnit = o.value(QStringLiteral("unit")).toString();
        if (r.strName.isEmpty()) addIssue(RuleField::Name, QCoreApplication::translate("CalcRules", "缺名字（name）"));
        else if (setNames.contains(r.strName)) addIssue(RuleField::Name, QCoreApplication::translate("CalcRules", "名字「%1」与前面的重复").arg(r.strName));
        setNames.insert(r.strName);
        const QString strLevel = o.value(QStringLiteral("level")).toString(QStringLiteral("NG"));
        if (strLevel == QLatin1String("Warn")) r.bWarn = true;
        else if (strLevel != QLatin1String("NG")) addIssue(RuleField::Level, QCoreApplication::translate("CalcRules", "级别只认 NG / Warn（写的是「%1」）").arg(strLevel));
        if (o.contains(QStringLiteral("min"))) {
            if (o.value(QStringLiteral("min")).isDouble()) r.dMin = o.value(QStringLiteral("min")).toDouble();
            else addIssue(RuleField::Min, QCoreApplication::translate("CalcRules", "下限（min）要是数"));
        }
        if (o.contains(QStringLiteral("max"))) {
            if (o.value(QStringLiteral("max")).isDouble()) r.dMax = o.value(QStringLiteral("max")).toDouble();
            else addIssue(RuleField::Max, QCoreApplication::translate("CalcRules", "上限（max）要是数"));
        }
        if (r.dMin > r.dMax) addIssue(RuleField::Min, QCoreApplication::translate("CalcRules", "下限 %1 大于上限 %2").arg(r.dMin).arg(r.dMax));
        if (r.strExpr.trimmed().isEmpty()) {
            addIssue(RuleField::Expr, QCoreApplication::translate("CalcRules", "缺表达式（expr）"));
        } else {
            expr::Error e;
            r.pProg = expr::compile(r.strExpr, &e);
            if (!r.pProg) addIssue(RuleField::Expr, QCoreApplication::translate("CalcRules", "表达式%1").arg(e.toString()), e.nLine, e.nCol);   // 「表达式第 L 行第 C 列：……」
        }
        if (!lstWhy.isEmpty()) {
            r.strError = QCoreApplication::translate("CalcRules", "%1%2：%3").arg(strWhere, r.strName.isEmpty() ? QString() : QCoreApplication::translate("CalcRules", "「%1」").arg(r.strName),
                                                      lstWhy.join(QCoreApplication::translate("CalcRules", "；")));
            r.pProg.reset();   // 写错的这条不跑
        }
        pRules->push_back(r);
    }
    return true;
}

}
