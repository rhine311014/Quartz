#include "CalcParams.h"
#include "ToolHelpers.h"   // validateParams
namespace quartz::tools {

// 20261031 ZJH 参数规格表：只有一个 rules 参数（JSON 数组文本）。只在第一次调用时建一次
const QVector<abi::ParamSpec>& CalcParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 函数内静态量，首次调用时由下面的 lambda 建好
        // 20260929 ZJH 只有一个参数：规则（Text 存 JSON 数组；规则表编辑器在 P5e，之前在属性面板里直接写）
        abi::ParamSpec rules;
        rules.strKey = QStringLiteral("rules");             // 20261031 ZJH 参数键，方案文件里按它存取
        rules.strLabel = QStringLiteral("规则");              // 20261031 ZJH 界面上的标签
        rules.tier = abi::ParamTier::Judge;   // 上下限属判定口径（同判定节点的规则）
        rules.strGroup = QStringLiteral("规则");              // 20261031 ZJH 属性面板里的分组
        rules.type = abi::ParamType::Text;                  // 20261031 ZJH 文本类型，存 JSON 数组原文
        rules.varDefault = QStringLiteral("[]");            // 20261031 ZJH 缺省空数组 = 没有规则
        // 20261031 ZJH 提示：规则 JSON 的写法、引用与多值、判定口径、提示级
        rules.strTip = QStringLiteral("JSON 数组，每条一个规则：{\"name\": \"间距\", \"expr\": \"abs({卡尺1.x} - {卡尺2.x})\", \"min\": 9.9, \"max\": 10.1}。"
                                      "expr 里引用上游写成 {节点.字段}，多值用 [k] 取第几个或 min / max / sum / avg / count 汇总；"
                                      "结果是数就按 min / max 判（缺省不限），是真假就真 = 合格；\"level\": \"Warn\" 的规则越限只提示、不判 NG");
        return QVector<abi::ParamSpec>{rules};  // 20261031 ZJH 交回只含这一个参数的规格表
    }();
    return s_vecSpecs;  // 20261031 ZJH 交回静态规格表
}

// 20261031 ZJH 装参数：钳位补缺省后解析规则。规则写错不拒绝，记下原因留给运行期报配置错
bool CalcParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;  // 20261031 ZJH 拷一份，validate 会就地补缺省
    if (!validateParams(specs(), checked, pErr, "Calc")) return false;  // 20261031 ZJH 单键校验不过才拒绝（原因已写进 pErr）
    m_strRules = checked.value(QStringLiteral("rules")).toString();     // 20261031 ZJH 记下规则原文（存盘原样写回）
    m_strRulesError.clear();         // 20261031 ZJH 先清掉上次的整段解析错误
    QString strErr;                  // 20261031 ZJH 整段解析错误的原因
    // 20260929 ZJH 不拒绝（裁定 P5-j）：整段写坏也照收，运行期报配置错；拒绝会让整个工位起不来
    if (!calc::parseRules(m_strRules, &m_vecRules, &strErr)) m_strRulesError = strErr;   // 20260929 ZJH P5e-1：公共目录那一份（裁定 P5-r）
    return true;                     // 20261031 ZJH 规则内容不影响接受
}

// 20261031 ZJH 参数写进方案 JSON：只有规则原文一个键
void CalcParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("rules"), m_strRules);   // 原文写回：用户的排版与没用到的键原样保留
}

// 20261031 ZJH 从方案 JSON 装回：转成参数集走 fromSet
void CalcParams::fromJson(const QJsonObject& o) {
    abi::ParamSet ps = abi::ParamSet::fromJson(o);  // 20261031 ZJH JSON 转成参数集
    QString strErr;         // 20261031 ZJH 原因丢弃（fromSet 只在单键校验不过时拒绝）
    fromSet(ps, &strErr);   // 走同一条校验，load(save()) 恒等
}

}
