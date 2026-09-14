#include "JudgeParams.h"
#include "ToolHelpers.h"   // 20260914 ZJH validateParams 的唯一出处
namespace quartz::tools {
const QVector<abi::ParamSpec>& JudgeParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        QVector<abi::ParamSpec> vec;
        abi::ParamSpec use;
        use.strKey = QStringLiteral("useNodes"); use.strLabel = QStringLiteral("参与节点"); use.tier = abi::ParamTier::Field; use.strGroup = QStringLiteral("汇总");
        use.type = abi::ParamType::Text; use.varDefault = QString(); use.strTip = QStringLiteral("参与 AND 的上游节点名，分号分隔；空 = 全部上游");
        vec.push_back(use);
        for (int i = 0; i < kRules; ++i) {
            const QString strGroup = QStringLiteral("规则%1").arg(i + 1);
            auto add = [&](const char* szSuffix, const char* szLabel, abi::ParamType type, const QVariant& varDefault) {
                abi::ParamSpec s;
                s.strKey = key(i, szSuffix); s.strLabel = QString::fromUtf8(szLabel); s.tier = abi::ParamTier::Judge; s.strGroup = strGroup; s.type = type; s.varDefault = varDefault;
                if (type == abi::ParamType::Double) { s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 3; }
                if (type == abi::ParamType::Enum) { s.lstEnumText = {QStringLiteral("差值（左−右）"), QStringLiteral("比值（左÷右）")}; s.lstEnumValue = {QStringLiteral("diff"), QStringLiteral("ratio")}; }
                vec.push_back(s);
            };
            add("Left", "左字段", abi::ParamType::Text, QString());
            add("Right", "右字段", abi::ParamType::Text, QString());
            add("Op", "运算", abi::ParamType::Enum, QStringLiteral("diff"));
            add("Min", "下限", abi::ParamType::Double, -1e9);
            add("Max", "上限", abi::ParamType::Double, 1e9);
            add("Name", "显示名", abi::ParamType::Text, QString());
        }
        return vec;
    }();
    return s_vecSpecs;
}
bool JudgeParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;
    if (!validateParams(specs(), checked, pErr, "Judge")) return false;
    m_lstUseNodes.clear();
    for (const QString& s : checked.value(QStringLiteral("useNodes")).toString().split(QLatin1Char(';'), Qt::SkipEmptyParts)) m_lstUseNodes << s.trimmed();
    for (int i = 0; i < kRules; ++i) {
        JudgeRule& r = m_rules[static_cast<size_t>(i)];
        r.strLeft = checked.value(key(i, "Left")).toString().trimmed();
        r.strRight = checked.value(key(i, "Right")).toString().trimmed();
        r.strOp = checked.value(key(i, "Op")).toString();
        r.dMin = checked.value(key(i, "Min")).toDouble();
        r.dMax = checked.value(key(i, "Max")).toDouble();
        r.strName = checked.value(key(i, "Name")).toString();
    }
    return true;
}
void JudgeParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("useNodes"), m_lstUseNodes.join(QLatin1Char(';')));
    for (int i = 0; i < kRules; ++i) {
        const JudgeRule& r = m_rules[static_cast<size_t>(i)];
        o.insert(key(i, "Left"), r.strLeft); o.insert(key(i, "Right"), r.strRight); o.insert(key(i, "Op"), r.strOp);
        o.insert(key(i, "Min"), r.dMin); o.insert(key(i, "Max"), r.dMax); o.insert(key(i, "Name"), r.strName);
    }
}
void JudgeParams::fromJson(const QJsonObject& o) {
    abi::ParamSet ps = abi::ParamSet::fromJson(o);
    QString strErr;
    fromSet(ps, &strErr);   // 20260903 ZJH 走同一条校验：坏值钳回来，load(save()) 仍恒等
}
}
