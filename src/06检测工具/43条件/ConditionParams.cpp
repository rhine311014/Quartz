#include "ConditionParams.h"
#include "ToolHelpers.h"   // 20260927 ZJH validateParams 的唯一出处
namespace quartz::tools {
namespace {
// 20260927 ZJH 存盘键与枚举一一对应（顺序即界面下拉顺序）
const QStringList& opKeys() {
    static const QStringList s_lst = {QStringLiteral("always"), QStringLiteral("isTrue"), QStringLiteral("isFalse"),
                                      QStringLiteral("equals"), QStringLiteral("notEquals")};
    return s_lst;
}
}   // namespace

QString ConditionParams::opKey(ConditionOp op) {
    return opKeys().at(static_cast<int>(op));   // 枚举值即下标
}

const QVector<abi::ParamSpec>& ConditionParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        QVector<abi::ParamSpec> vec;
        // 20260927 ZJH 比较类的四种写法都要条件源；只有「总是执行」不看它
        const QVariantList lstNeedSource = {QStringLiteral("isTrue"), QStringLiteral("isFalse"), QStringLiteral("equals"), QStringLiteral("notEquals")};
        abi::ParamSpec op;
        op.strKey = QStringLiteral("op"); op.strLabel = QStringLiteral("什么时候执行"); op.tier = abi::ParamTier::Field; op.strGroup = QStringLiteral("条件");
        op.type = abi::ParamType::Enum; op.varDefault = QStringLiteral("always");
        op.lstEnumText = {QStringLiteral("总是执行（还没设条件）"), QStringLiteral("条件源为真时执行"), QStringLiteral("条件源为假时执行"),
                          QStringLiteral("条件源等于比较值时执行"), QStringLiteral("条件源不等于比较值时执行")};
        for (const QString& k : opKeys()) op.lstEnumValue << k;
        op.strTip = QStringLiteral("连在本节点后面的节点都归它管：不放行时那一支整支不跑，记「不适用」，不算 NG。"
                                   "按同一个条件源分几支（正面 / 反面、型号 1 / 2）时，每支放一个条件节点");
        vec.push_back(op);
        abi::ParamSpec src;
        src.strKey = QStringLiteral("source"); src.strLabel = QStringLiteral("条件源"); src.tier = abi::ParamTier::Field; src.strGroup = QStringLiteral("条件");
        src.type = abi::ParamType::Text; src.varDefault = QString();
        src.strDependKey = QStringLiteral("op"); src.lstShowWhen = lstNeedSource;
        src.strTip = QStringLiteral("上游某个节点的输出，写成「节点.字段」，例如「形状匹配.templateName」「PLC读.values」「形状匹配.found」。"
                                    "条件源节点这一件没跑成或被跳过时不判断、这一支不跑");
        vec.push_back(src);
        abi::ParamSpec idx;
        idx.strKey = QStringLiteral("index"); idx.strLabel = QStringLiteral("第几个值"); idx.tier = abi::ParamTier::Field; idx.strGroup = QStringLiteral("条件");
        idx.type = abi::ParamType::Int; idx.varDefault = 1; idx.varMin = 1; idx.varMax = 64;
        idx.strDependKey = QStringLiteral("op"); idx.lstShowWhen = lstNeedSource;
        idx.strTip = QStringLiteral("条件源是多值字段时取第几个（从 1 数）。PLC 整块读寄存器时，型号往往不在第一个");
        vec.push_back(idx);
        abi::ParamSpec val;
        val.strKey = QStringLiteral("value"); val.strLabel = QStringLiteral("比较值"); val.tier = abi::ParamTier::Field; val.strGroup = QStringLiteral("条件");
        val.type = abi::ParamType::Text; val.varDefault = QString();
        val.strDependKey = QStringLiteral("op"); val.lstShowWhen = {QStringLiteral("equals"), QStringLiteral("notEquals")};
        val.strTip = QStringLiteral("两边都是数就按数比（1 与 1.0 相等）；否则按文字比，区分大小写——模板名要与匹配节点里的写法一字不差");
        vec.push_back(val);
        abi::ParamSpec none;
        none.strKey = QStringLiteral("allowNone"); none.strLabel = QStringLiteral("落空也算合格"); none.tier = abi::ParamTier::Expert;
        none.strGroup = QStringLiteral("条件"); none.type = abi::ParamType::Bool; none.varDefault = false;
        none.strDependKey = QStringLiteral("op"); none.lstShowWhen = lstNeedSource;
        none.strTip = QStringLiteral("缺省不勾：同一个条件源的几个条件这一件**都没放行**（例如 PLC 读到型号 3，却只有 1、2 两支），"
                                     "说明这一件一项都没检，判不合格。只有「可选加测」这种不放行也无妨的支才勾上");
        vec.push_back(none);
        return vec;
    }();
    return s_vecSpecs;
}

bool ConditionParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;
    if (!validateParams(specs(), checked, pErr, "Condition")) return false;   // 单键越界由规格钳位（validate 是钳位不是拒绝）
    const qsizetype nOp = opKeys().indexOf(checked.value(QStringLiteral("op")).toString());   // 20260929 ZJH 写法在清单里的序号，-1 = 认不出
    m_op = nOp < 0 ? ConditionOp::Always : static_cast<ConditionOp>(nOp);   // 认不出的写法按「总是执行」——与缺省同一个安全方向
    m_strSource = checked.value(QStringLiteral("source")).toString().trimmed();
    m_nIndex = checked.value(QStringLiteral("index")).toInt();
    m_strValue = checked.value(QStringLiteral("value")).toString().trimmed();
    m_bAllowNone = checked.value(QStringLiteral("allowNone")).toBool();
    return true;   // 跨键约束（比较类没填条件源等）不在这里拒绝：拒绝会让整个工位起不来；运行期报配置错、编辑期体检报错
}

void ConditionParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("op"), opKey(m_op));
    o.insert(QStringLiteral("source"), m_strSource);
    o.insert(QStringLiteral("index"), m_nIndex);
    o.insert(QStringLiteral("value"), m_strValue);
    o.insert(QStringLiteral("allowNone"), m_bAllowNone);
}

void ConditionParams::fromJson(const QJsonObject& o) {
    abi::ParamSet ps = abi::ParamSet::fromJson(o);
    QString strErr;
    fromSet(ps, &strErr);   // 20260927 ZJH 走同一条校验：坏值钳回来，load(save()) 仍恒等
}
}
