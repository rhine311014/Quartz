#include "ConditionParams.h"
#include "ToolHelpers.h"   // 20260927 ZJH validateParams 的唯一出处
namespace quartz::tools {
namespace {
// 20260927 ZJH 存盘键与枚举一一对应（顺序即界面下拉顺序）
const QStringList& opKeys() {
    // 20261031 ZJH 五个存盘键，顺序与 ConditionOp 枚举一致
    static const QStringList s_lst = {QStringLiteral("always"), QStringLiteral("isTrue"), QStringLiteral("isFalse"),
                                      QStringLiteral("equals"), QStringLiteral("notEquals")};
    return s_lst;  // 20261031 ZJH 返回全进程共用的这一份
}
}   // namespace

// 20261031 ZJH 枚举转存盘键
QString ConditionParams::opKey(ConditionOp op) {
    return opKeys().at(static_cast<int>(op));   // 枚举值即下标
}

// 20261031 ZJH 条件节点的参数规格：五个键，界面据此生成控件
const QVector<abi::ParamSpec>& ConditionParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时建一次，之后共用
        QVector<abi::ParamSpec> vec;                        // 20261031 ZJH 逐个追加的规格
        // 20260927 ZJH 比较类的四种写法都要条件源；只有「总是执行」不看它
        const QVariantList lstNeedSource = {QStringLiteral("isTrue"), QStringLiteral("isFalse"), QStringLiteral("equals"), QStringLiteral("notEquals")};
        abi::ParamSpec op;  // 20261031 ZJH 什么时候执行（五选一下拉）
        // 20261031 ZJH 键 op，现场档，归「条件」组
        op.strKey = QStringLiteral("op"); op.strLabel = QStringLiteral("什么时候执行"); op.tier = abi::ParamTier::Field; op.strGroup = QStringLiteral("条件");
        op.type = abi::ParamType::Enum; op.varDefault = QStringLiteral("always");  // 20261031 ZJH 枚举，缺省总是执行（理由见头文件）
        // 20261031 ZJH 下拉里显示的五条文字，与存盘键同序
        op.lstEnumText = {QStringLiteral("总是执行（还没设条件）"), QStringLiteral("条件源为真时执行"), QStringLiteral("条件源为假时执行"),
                          QStringLiteral("条件源等于比较值时执行"), QStringLiteral("条件源不等于比较值时执行")};
        for (const QString& k : opKeys()) op.lstEnumValue << k;                    // 20261031 ZJH 存盘值就是五个键
        // 20261031 ZJH 悬停提示：不放行时整支不跑、不算 NG
        op.strTip = QStringLiteral("连在本节点后面的节点都归它管：不放行时那一支整支不跑，记「不适用」，不算 NG。"
                                   "按同一个条件源分几支（正面 / 反面、型号 1 / 2）时，每支放一个条件节点");
        vec.push_back(op);  // 20261031 ZJH 第 1 个参数入表
        abi::ParamSpec src;  // 20261031 ZJH 条件源
        // 20261031 ZJH 键 source，现场档文本框
        src.strKey = QStringLiteral("source"); src.strLabel = QStringLiteral("条件源"); src.tier = abi::ParamTier::Field; src.strGroup = QStringLiteral("条件");
        src.type = abi::ParamType::Text; src.varDefault = QString();  // 20261031 ZJH 文本，缺省空（没选）
        src.strDependKey = QStringLiteral("op"); src.lstShowWhen = lstNeedSource;  // 20261031 ZJH 只在四种比较写法下显示
        // 20261031 ZJH 提示写法「节点.字段」，以及条件源没跑成时的行为
        src.strTip = QStringLiteral("上游某个节点的输出，写成「节点.字段」，例如「形状匹配.templateName」「PLC读.values」「形状匹配.found」。"
                                    "条件源节点这一件没跑成或被跳过时不判断、这一支不跑");
        vec.push_back(src);  // 20261031 ZJH 第 2 个参数入表
        abi::ParamSpec idx;  // 20261031 ZJH 多值字段取第几个
        // 20261031 ZJH 键 index，现场档
        idx.strKey = QStringLiteral("index"); idx.strLabel = QStringLiteral("第几个值"); idx.tier = abi::ParamTier::Field; idx.strGroup = QStringLiteral("条件");
        idx.type = abi::ParamType::Int; idx.varDefault = 1; idx.varMin = 1; idx.varMax = 64;  // 20261031 ZJH 整数 1..64，缺省取第 1 个
        idx.strDependKey = QStringLiteral("op"); idx.lstShowWhen = lstNeedSource;             // 20261031 ZJH 同样只在比较写法下显示
        // 20261031 ZJH 提示：从 1 数，PLC 整块读时型号常不在首位
        idx.strTip = QStringLiteral("条件源是多值字段时取第几个（从 1 数）。PLC 整块读寄存器时，型号往往不在第一个");
        vec.push_back(idx);  // 20261031 ZJH 第 3 个参数入表
        abi::ParamSpec val;  // 20261031 ZJH 比较值
        // 20261031 ZJH 键 value，现场档
        val.strKey = QStringLiteral("value"); val.strLabel = QStringLiteral("比较值"); val.tier = abi::ParamTier::Field; val.strGroup = QStringLiteral("条件");
        val.type = abi::ParamType::Text; val.varDefault = QString();  // 20261031 ZJH 文本，缺省空（运行时空值报配置错）
        // 20261031 ZJH 只在等于 / 不等于两种写法下显示
        val.strDependKey = QStringLiteral("op"); val.lstShowWhen = {QStringLiteral("equals"), QStringLiteral("notEquals")};
        // 20261031 ZJH 提示：两边是数按数比，否则按文字比
        val.strTip = QStringLiteral("两边都是数就按数比（1 与 1.0 相等）；否则按文字比，区分大小写——模板名要与匹配节点里的写法一字不差");
        vec.push_back(val);  // 20261031 ZJH 第 4 个参数入表
        abi::ParamSpec none;  // 20261031 ZJH 落空也算合格
        // 20261031 ZJH 键 allowNone，专家档
        none.strKey = QStringLiteral("allowNone"); none.strLabel = QStringLiteral("落空也算合格"); none.tier = abi::ParamTier::Expert;
        // 20261031 ZJH 归「条件」组，勾选框，缺省不勾
        none.strGroup = QStringLiteral("条件"); none.type = abi::ParamType::Bool; none.varDefault = false;
        none.strDependKey = QStringLiteral("op"); none.lstShowWhen = lstNeedSource;  // 20261031 ZJH 只在比较写法下显示
        // 20261031 ZJH 提示：同源的几个条件都没放行时判不合格，只有可选的支才勾
        none.strTip = QStringLiteral("缺省不勾：同一个条件源的几个条件这一件**都没放行**（例如 PLC 读到型号 3，却只有 1、2 两支），"
                                     "说明这一件一项都没检，判不合格。只有「可选加测」这种不放行也无妨的支才勾上");
        vec.push_back(none);  // 20261031 ZJH 第 5 个参数入表
        return vec;           // 20261031 ZJH 交给静态变量保存
    }();
    return s_vecSpecs;        // 20261031 ZJH 返回全进程共用的规格表
}

// 20261031 ZJH 校验参数集并装进成员，校验不过返回假并写原因
bool ConditionParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;  // 20261031 ZJH 拷一份，校验时就地钳位、补缺省
    if (!validateParams(specs(), checked, pErr, "Condition")) return false;   // 单键越界由规格钳位（validate 是钳位不是拒绝）
    const qsizetype nOp = opKeys().indexOf(checked.value(QStringLiteral("op")).toString());   // 20260929 ZJH 写法在清单里的序号，-1 = 认不出
    m_op = nOp < 0 ? ConditionOp::Always : static_cast<ConditionOp>(nOp);   // 认不出的写法按「总是执行」——与缺省同一个安全方向
    m_strSource = checked.value(QStringLiteral("source")).toString().trimmed();               // 20261031 ZJH 条件源去首尾空白
    m_nIndex = checked.value(QStringLiteral("index")).toInt();              // 20261031 ZJH 第几个值（已钳在 1..64）
    m_strValue = checked.value(QStringLiteral("value")).toString().trimmed();                 // 20261031 ZJH 比较值去首尾空白
    m_bAllowNone = checked.value(QStringLiteral("allowNone")).toBool();                       // 20261031 ZJH 落空也算合格
    return true;   // 跨键约束（比较类没填条件源等）不在这里拒绝：拒绝会让整个工位起不来；运行期报配置错、编辑期体检报错
}

// 20261031 ZJH 参数写成 JSON，键与规格表一致
void ConditionParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("op"), opKey(m_op));  // 20261031 ZJH 枚举存成键串
    o.insert(QStringLiteral("source"), m_strSource);  // 20261031 ZJH 条件源原样存
    o.insert(QStringLiteral("index"), m_nIndex);      // 20261031 ZJH 第几个值
    o.insert(QStringLiteral("value"), m_strValue);    // 20261031 ZJH 比较值
    o.insert(QStringLiteral("allowNone"), m_bAllowNone);  // 20261031 ZJH 落空也算合格
}

// 20261031 ZJH 从存盘 JSON 恢复参数
void ConditionParams::fromJson(const QJsonObject& o) {
    abi::ParamSet ps = abi::ParamSet::fromJson(o);  // 20261031 ZJH JSON 转成参数集
    QString strErr;         // 20261031 ZJH 收校验原因，读盘这里不往外报
    fromSet(ps, &strErr);   // 20260927 ZJH 走同一条校验：坏值钳回来，load(save()) 仍恒等
}
}
