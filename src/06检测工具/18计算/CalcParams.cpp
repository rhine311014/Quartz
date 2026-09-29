#include "CalcParams.h"
#include "ToolHelpers.h"   // validateParams
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>
namespace quartz::tools {

const QVector<abi::ParamSpec>& CalcParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        // 20260929 ZJH 只有一个参数：规则（Text 存 JSON 数组；规则表编辑器在 P5e，之前在属性面板里直接写）
        abi::ParamSpec rules;
        rules.strKey = QStringLiteral("rules");
        rules.strLabel = QStringLiteral("规则");
        rules.tier = abi::ParamTier::Judge;   // 上下限属判定口径（同判定节点的规则）
        rules.strGroup = QStringLiteral("规则");
        rules.type = abi::ParamType::Text;
        rules.varDefault = QStringLiteral("[]");
        rules.strTip = QStringLiteral("JSON 数组，每条一个规则：{\"name\": \"间距\", \"expr\": \"abs({卡尺1.x} - {卡尺2.x})\", \"min\": 9.9, \"max\": 10.1}。"
                                      "expr 里引用上游写成 {节点.字段}，多值用 [k] 取第几个或 min / max / sum / avg / count 汇总；"
                                      "结果是数就按 min / max 判（缺省不限），是真假就真 = 合格；\"level\": \"Warn\" 的规则越限只提示、不判 NG");
        return QVector<abi::ParamSpec>{rules};
    }();
    return s_vecSpecs;
}

bool CalcParams::parseRules(const QString& strJson, QVector<CalcRule>* pRules, QString* pErr) {
    pRules->clear();
    const QString s = strJson.trimmed();
    if (s.isEmpty()) return true;   // 空 = 没有规则
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(s.toUtf8(), &pe);
    if (pe.error != QJsonParseError::NoError) {
        if (pErr) *pErr = QStringLiteral("规则不是合法的 JSON：%1（第 %2 个字符附近）").arg(pe.errorString()).arg(pe.offset);
        return false;
    }
    if (!doc.isArray()) {
        if (pErr) *pErr = QStringLiteral("规则要写成 JSON 数组：[ {\"name\": …, \"expr\": …}, … ]");
        return false;
    }
    const QJsonArray arr = doc.array();
    QSet<QString> setNames;   // 查重
    for (int i = 0; i < arr.size(); ++i) {
        CalcRule r;
        const QString strWhere = QStringLiteral("第 %1 条规则").arg(i + 1);
        if (!arr.at(i).isObject()) {
            r.strError = strWhere + QStringLiteral("要写成 {\"name\": …, \"expr\": …}");
            pRules->push_back(r);
            continue;
        }
        const QJsonObject o = arr.at(i).toObject();
        r.strName = o.value(QStringLiteral("name")).toString().trimmed();
        r.strExpr = o.value(QStringLiteral("expr")).toString();
        r.strUnit = o.value(QStringLiteral("unit")).toString();
        QStringList lstWhy;   // 这一条的毛病（可能不止一处，一次说全）
        if (r.strName.isEmpty()) lstWhy << QStringLiteral("缺名字（name）");
        else if (setNames.contains(r.strName)) lstWhy << QStringLiteral("名字「%1」与前面的重复").arg(r.strName);
        setNames.insert(r.strName);
        const QString strLevel = o.value(QStringLiteral("level")).toString(QStringLiteral("NG"));
        if (strLevel == QLatin1String("Warn")) r.bWarn = true;
        else if (strLevel != QLatin1String("NG")) lstWhy << QStringLiteral("级别只认 NG / Warn（写的是「%1」）").arg(strLevel);
        if (o.contains(QStringLiteral("min"))) {
            if (o.value(QStringLiteral("min")).isDouble()) r.dMin = o.value(QStringLiteral("min")).toDouble();
            else lstWhy << QStringLiteral("下限（min）要是数");
        }
        if (o.contains(QStringLiteral("max"))) {
            if (o.value(QStringLiteral("max")).isDouble()) r.dMax = o.value(QStringLiteral("max")).toDouble();
            else lstWhy << QStringLiteral("上限（max）要是数");
        }
        if (r.dMin > r.dMax) lstWhy << QStringLiteral("下限 %1 大于上限 %2").arg(r.dMin).arg(r.dMax);
        if (r.strExpr.trimmed().isEmpty()) {
            lstWhy << QStringLiteral("缺表达式（expr）");
        } else {
            expr::Error e;
            r.pProg = expr::compile(r.strExpr, &e);
            if (!r.pProg) lstWhy << QStringLiteral("表达式%1").arg(e.toString());   // 「表达式第 L 行第 C 列：……」
        }
        if (!lstWhy.isEmpty()) {
            r.strError = QStringLiteral("%1%2：%3").arg(strWhere, r.strName.isEmpty() ? QString() : QStringLiteral("「%1」").arg(r.strName),
                                                      lstWhy.join(QStringLiteral("；")));
            r.pProg.reset();   // 写错的这条不跑
        }
        pRules->push_back(r);
    }
    return true;
}

bool CalcParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;
    if (!validateParams(specs(), checked, pErr, "Calc")) return false;
    m_strRules = checked.value(QStringLiteral("rules")).toString();
    m_strRulesError.clear();
    QString strErr;
    // 20260929 ZJH 不拒绝（裁定 P5-j）：整段写坏也照收，运行期报配置错；拒绝会让整个工位起不来
    if (!parseRules(m_strRules, &m_vecRules, &strErr)) m_strRulesError = strErr;
    return true;
}

void CalcParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("rules"), m_strRules);   // 原文写回：用户的排版与没用到的键原样保留
}

void CalcParams::fromJson(const QJsonObject& o) {
    abi::ParamSet ps = abi::ParamSet::fromJson(o);
    QString strErr;
    fromSet(ps, &strErr);   // 走同一条校验，load(save()) 恒等
}

}
