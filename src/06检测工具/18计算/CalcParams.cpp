#include "CalcParams.h"
#include "ToolHelpers.h"   // validateParams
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

bool CalcParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;
    if (!validateParams(specs(), checked, pErr, "Calc")) return false;
    m_strRules = checked.value(QStringLiteral("rules")).toString();
    m_strRulesError.clear();
    QString strErr;
    // 20260929 ZJH 不拒绝（裁定 P5-j）：整段写坏也照收，运行期报配置错；拒绝会让整个工位起不来
    if (!calc::parseRules(m_strRules, &m_vecRules, &strErr)) m_strRulesError = strErr;   // 20260929 ZJH P5e-1：公共目录那一份（裁定 P5-r）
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
