#include "JudgeParams.h"
#include "ToolHelpers.h"   // 20260914 ZJH validateParams 的唯一出处
namespace quartz::tools {
// 20261031 ZJH 判定的参数规格表：参与节点一行，加 4 组规则各 7 行。首次调用时建好，之后一直复用
const QVector<abi::ParamSpec>& JudgeParams::specs() {
    // 20261031 ZJH 函数内静态量加立即调用的 lambda：整个进程只建一次，C++11 起初始化线程安全
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        QVector<abi::ParamSpec> vec;  // 20261031 ZJH 按属性表的显示顺序逐条追加
        abi::ParamSpec use;           // 20261031 ZJH 参与节点：逐项手填规格
        // 20261031 ZJH 键名、显示名、现场层、分组「汇总」
        use.strKey = QStringLiteral("useNodes"); use.strLabel = QStringLiteral("参与节点"); use.tier = abi::ParamTier::Field; use.strGroup = QStringLiteral("汇总");
        // 20261031 ZJH 文本类型，缺省空（= 全部上游），提示写明分隔符
        use.type = abi::ParamType::Text; use.varDefault = QString(); use.strTip = QStringLiteral("参与 AND 的上游节点名，分号分隔；空 = 全部上游");
        vec.push_back(use);           // 20261031 ZJH 入表
        // 20261031 ZJH 逐槽生成规则组：槽号 0 到 3，界面上显示 1 到 4
        for (int i = 0; i < kRules; ++i) {
            const QString strGroup = QStringLiteral("规则%1").arg(i + 1);  // 20261031 ZJH 分组名「规则 N」
            // 20261031 ZJH 往表里加一行本槽参数的小工具：键名按槽号拼，层级都是判定层
            auto add = [&](const char* szSuffix, const char* szLabel, abi::ParamType type, const QVariant& varDefault) {
                abi::ParamSpec s;  // 20261031 ZJH 新的一行规格
                // 20261031 ZJH 键名、显示名、层级、分组、类型与缺省
                s.strKey = key(i, szSuffix); s.strLabel = QString::fromUtf8(szLabel); s.tier = abi::ParamTier::Judge; s.strGroup = strGroup; s.type = type; s.varDefault = varDefault;
                // 20261031 ZJH 数值类（上下限）：量程放开到哨兵值，三位小数
                if (type == abi::ParamType::Double) { s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 3; }
                // 20261031 ZJH 枚举类先按「运算」填差值与比值两档，多值取法加完后再改写
                if (type == abi::ParamType::Enum) { s.lstEnumText = {QStringLiteral("差值（左−右）"), QStringLiteral("比值（左÷右）")}; s.lstEnumValue = {QStringLiteral("diff"), QStringLiteral("ratio")}; }
                vec.push_back(s);  // 20261031 ZJH 入表
            };
            // 20260928 ZJH ⑤a P4：「多值取法」排在规则组第一行——人从上往下填，先定取法，左字段的候选（选…）才对
            add("Agg", "多值取法", abi::ParamType::Enum, QStringLiteral("none"));
            // 20261031 ZJH 多值取法的四档显示文字（覆盖小工具填的运算两档）
            vec.last().lstEnumText = {QStringLiteral("只收单值"), QStringLiteral("每个都在限内"), QStringLiteral("取最小"), QStringLiteral("取最大")};
            // 20261031 ZJH 对应的存盘取值
            vec.last().lstEnumValue = {QStringLiteral("none"), QStringLiteral("all"), QStringLiteral("min"), QStringLiteral("max")};
            // 20261031 ZJH 悬停提示：各档怎么比，NaN 与空列表怎么判
            vec.last().strTip = QStringLiteral("左字段有多个值（一图多件的「分数（全部）」、卡尺阵列的各点值……）时怎么比：每个都在限内——任一个超限就不合格，"
                                               "值写最差的那一个；取最小 / 取最大——拿那一个比上下限。有没量到的（NaN）或一个值都没有，直接判不合格。"
                                               "看趋势、做 SPC 用取最小、取最大各一条（每个都在限内的「最差那个」会在上下两侧跳）");
            add("Left", "左字段", abi::ParamType::Text, QString());  // 20261031 ZJH 左字段：节点.字段
            add("Right", "右字段", abi::ParamType::Text, QString());  // 20261031 ZJH 右字段：可空，空 = 左字段直接比上下限
            add("Op", "运算", abi::ParamType::Enum, QStringLiteral("diff"));  // 20261031 ZJH 运算：缺省差值
            add("Min", "下限", abi::ParamType::Double, -1e9);                 // 20261031 ZJH 下限：缺省 -1e9 即不判
            add("Max", "上限", abi::ParamType::Double, 1e9);                  // 20261031 ZJH 上限：缺省 1e9 即不判
            add("Name", "显示名", abi::ParamType::Text, QString());            // 20261031 ZJH 检查项显示名：空就叫「规则 N」
        }
        return vec;  // 20261031 ZJH 交出建好的规格表
    }();
    return s_vecSpecs;  // 20261031 ZJH 返回全进程共享的那一份
}
// 20261031 ZJH 把参数集校验后写进成员。返回真 = 接受，返回假 = 拒绝，原因写进 pErr，成员一个都不改
bool JudgeParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;  // 20261031 ZJH 拷一份：校验要就地钳位、填缺省
    if (!validateParams(specs(), checked, pErr, "Judge")) return false;  // 20261031 ZJH 钳位填缺省，越界落 WARN，枚举不认就拒绝
    m_lstUseNodes.clear();           // 20261031 ZJH 先清掉旧的参与节点
    // 20261031 ZJH 按分号拆参与节点名，跳过空段，每项再去掉首尾空白
    for (const QString& s : checked.value(QStringLiteral("useNodes")).toString().split(QLatin1Char(';'), Qt::SkipEmptyParts)) m_lstUseNodes << s.trimmed();
    // 20261031 ZJH 逐槽读规则
    for (int i = 0; i < kRules; ++i) {
        JudgeRule& r = m_rules[static_cast<size_t>(i)];  // 20261031 ZJH 本槽规则（引用，直接改成员）
        r.strLeft = checked.value(key(i, "Left")).toString().trimmed();  // 20261031 ZJH 左字段，去首尾空白
        r.strRight = checked.value(key(i, "Right")).toString().trimmed();  // 20261031 ZJH 右字段，去首尾空白
        r.strOp = checked.value(key(i, "Op")).toString();                  // 20261031 ZJH 运算
        r.dMin = checked.value(key(i, "Min")).toDouble();                  // 20261031 ZJH 下限
        r.dMax = checked.value(key(i, "Max")).toDouble();                  // 20261031 ZJH 上限
        r.strName = checked.value(key(i, "Name")).toString();              // 20261031 ZJH 显示名
        r.strAgg = checked.value(key(i, "Agg")).toString();   // 20260928 ZJH ⑤a P4
    }
    return true;  // 20261031 ZJH 接受
}
// 20261031 ZJH 把成员按键名写进 JSON 存配方，键名与规格表一一对应
void JudgeParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("useNodes"), m_lstUseNodes.join(QLatin1Char(';')));  // 20261031 ZJH 参与节点按分号拼回一个串
    // 20261031 ZJH 逐槽写规则
    for (int i = 0; i < kRules; ++i) {
        const JudgeRule& r = m_rules[static_cast<size_t>(i)];                    // 20261031 ZJH 本槽规则
        // 20261031 ZJH 左字段、右字段与运算
        o.insert(key(i, "Left"), r.strLeft); o.insert(key(i, "Right"), r.strRight); o.insert(key(i, "Op"), r.strOp);
        // 20261031 ZJH 上下限与显示名
        o.insert(key(i, "Min"), r.dMin); o.insert(key(i, "Max"), r.dMax); o.insert(key(i, "Name"), r.strName);
        o.insert(key(i, "Agg"), r.strAgg);   // 20260928 ZJH ⑤a P4：漏了 toJson 的表现是一存盘再打开就退回「只收单值」
    }
}
// 20261031 ZJH 从配方 JSON 读回：走 fromSet 同一条校验，缺键取缺省
void JudgeParams::fromJson(const QJsonObject& o) {
    abi::ParamSet ps = abi::ParamSet::fromJson(o);  // 20261031 ZJH JSON 转成参数集
    QString strErr;         // 20261031 ZJH 被拒时的原因（读配方时不用）
    fromSet(ps, &strErr);   // 20260903 ZJH 走同一条校验：坏值钳回来，load(save()) 仍恒等
}
}
