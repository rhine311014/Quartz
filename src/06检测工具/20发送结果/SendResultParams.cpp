// 20260913 ZJH M4-P5 Task17：发送结果参数与模板展开
#include "SendResultParams.h"
#include "ResultTable.h"
#include "RunContext.h"
#include "ToolContext.h"
#include <QRegularExpression>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

namespace {
// 20261031 ZJH 结束符的显示文字（四种）
const QStringList  kTermText  = {QStringLiteral("无"), QStringLiteral("CR (\\r)"),
                                 QStringLiteral("LF (\\n)"), QStringLiteral("CRLF (\\r\\n)")};
// 20261031 ZJH 结束符的取值，与显示文字一一对应
const QVariantList kTermValue = {QStringLiteral("none"), QStringLiteral("CR"),
                                 QStringLiteral("LF"), QStringLiteral("CRLF")};
const QStringList  kMissText  = {QStringLiteral("整条失败"), QStringLiteral("替成空串")};  // 20261031 ZJH 缺字段策略的显示文字
const QVariantList kMissValue = {QStringLiteral("fail"), QStringLiteral("empty")};  // 20261031 ZJH 缺字段策略的取值，与显示文字一一对应

// 20261031 ZJH 结束符取值文字转成枚举，认不出的一律按 CR
SendTerminator termFromText(const QString& s) {
    if (s == QLatin1String("none")) return SendTerminator::None;                    // 20261031 ZJH none：不加结束符
    if (s == QLatin1String("LF"))   return SendTerminator::Lf;                      // 20261031 ZJH LF：换行
    if (s == QLatin1String("CRLF")) return SendTerminator::CrLf;                    // 20261031 ZJH CRLF：回车换行
    return SendTerminator::Cr;  // 20261031 ZJH 其余（含 CR）按回车
}
}   // namespace

// 20261031 ZJH 结束符对应的字节
QByteArray SendResultParams::terminatorBytes() const {
    // 20261031 ZJH 按枚举给字节
    switch (m_terminator) {
        case SendTerminator::None: return QByteArray();  // 20261031 ZJH 无：空
        case SendTerminator::Lf:   return QByteArrayLiteral("\n");  // 20261031 ZJH 换行
        case SendTerminator::CrLf: return QByteArrayLiteral("\r\n");  // 20261031 ZJH 回车换行
        case SendTerminator::Cr:  // 20261031 ZJH 回车（与缺省同一分支）
        default:                   return QByteArrayLiteral("\r");    // 20261031 ZJH 缺省回车
    }
}

// 20261031 ZJH 展开报文模板：原文照抄，占位符换成内建值或结果表里的单值，失败时写明是哪个占位符
bool expandSendTemplate(const QString& strTemplate, const abi::ToolContext& ctx,
                        const QString& strNumberFormat, SendOnMissing onMissing,
                        QString* pOut, QString* pErr) {
    if (!pOut) return false;  // 20261031 ZJH 没有出参就不展开
    // 20260913 ZJH 非贪婪匹配，不许跨越右花括号：`{a}x{b}` 必须切成两个占位符而不是一个
    static const QRegularExpression re(QStringLiteral(R"(\{([^{}]*)\})"));

    QString out;           // 20261031 ZJH 展开结果
    qsizetype nLast = 0;   // 20260929 ZJH 上一个占位符之后的位置（下一段原文的起点）；与 QString 下标同型
    QRegularExpressionMatchIterator it = re.globalMatch(strTemplate);  // 20261031 ZJH 逐个找占位符
    // 20261031 ZJH 按出现顺序处理每个占位符
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();                   // 20261031 ZJH 这一个占位符
        out += strTemplate.mid(nLast, m.capturedStart() - nLast);      // 20261031 ZJH 占位符前面那段原文照抄
        nLast = m.capturedEnd();  // 20261031 ZJH 下一段原文从占位符之后开始
        const QString strName = m.captured(1).trimmed();               // 20261031 ZJH 花括号里的名字（去首尾空白）

        // ---- 四个内建 ----
        if (strName == QLatin1String("station")) { out += ctx.pRun->strStation; continue; }
        // 20261031 ZJH seq：运行序号
        if (strName == QLatin1String("seq"))     { out += QString::number(ctx.pRun->nRunSeq); continue; }
        // 20261031 ZJH partNo：件号，没有帧信息时为 0
        if (strName == QLatin1String("partNo")) {
            out += QString::number(ctx.frame() ? ctx.frame()->nPartNo : 0);  // 20261031 ZJH 写件号
            continue;
        }
        // 20261031 ZJH result：结果表里已发布的 ok 有没有为假的
        if (strName == QLatin1String("result")) {
            // 20260913 ZJH 本切片**没有**工位级判定结果可读：那是 RunRecord::bOk，在全部算子跑完之后才定。
            // 这里的口径是「结果表里已发布的任何 ok 字段有没有为假的」，查不到任何判定字段时取 OK。
            // 这条限制写进 README 与验收记录的遗留清单——真正的工位判定要等 M4-T4 把发送挪到
            // 判定之后，或由判定算子把 ok 显式写进结果表
            bool bAllOk = true;
            // 20261031 ZJH 扫结果表里所有以 .ok 结尾的字段
            for (const QString& strKey : ctx.table().scalarKeys()) {
                if (!strKey.endsWith(QLatin1String(".ok"))) continue;  // 20261031 ZJH 不是判定字段跳过
                const QVariantList vals = ctx.table().scalar(strKey);  // 20261031 ZJH 这个 ok 字段的值
                // 20261031 ZJH 有一个为假就是 NG，不必再看
                if (!vals.isEmpty() && !vals.first().toBool()) { bAllOk = false; break; }
            }
            out += bAllOk ? QStringLiteral("OK") : QStringLiteral("NG");  // 20261031 ZJH 写 OK / NG
            continue;
        }

        // ---- 结果表字段 ----
        // 20260927 ZJH ④ 条件跳过（Ruling ④-f）：字段所在节点这一件**不适用**（条件没放行，引擎写了 branch 标记）→ 留空，
        // 不走 onMissing——汇合之后的模板写着两支的字段，每件必有一支没走，按「缺字段整条失败」就是每件都发不出去。
        // 只认 branch 标记：上游失败 / 停用照旧走 onMissing（缺省整条失败）
        {
            const qsizetype nDot = strName.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 「节点.字段」里最后一个点的位置
            if (nDot > 0 && abi::isBranchSkipped(ctx.table(), strName.left(nDot))) continue;   // 替成空串
        }
        // 20261031 ZJH 结果表里没有这个字段
        if (!ctx.table().hasScalar(strName)) {
            // 20261031 ZJH 缺字段整条失败
            if (onMissing == SendOnMissing::Fail) {
                // 20261031 ZJH 有出参就写明是哪个占位符
                if (pErr) {
                    // 20261031 ZJH 原因：点名占位符
                    *pErr = QCoreApplication::translate("SendResultParams", "模板占位符 {%1}：结果表里没有这个字段（上游节点是否失败？）")
                                .arg(strName);
                }
                return false;  // 20261031 ZJH 整条失败
            }
            continue;   // Empty：替成空串
        }
        const QVariantList vals = ctx.table().scalar(strName);  // 20261031 ZJH 这个字段的值
        // 20260928 ZJH ⑤a：多值字段（码文全部、一图多件的 rows……）**不取第一个**——原先静默发第 1 个值。整条不发、点名本件几个值；
        // 不看 onMissing：这是配置错（多值接到了模板里），不是上游没跑。把列表拼成一串发出是另一个需求（暂不支持）
        if (vals.size() > 1) {
            // 20261031 ZJH 有出参就写明是哪个占位符、有几个值
            if (pErr) {
                // 20261031 ZJH 原因：多值字段不能放进模板
                *pErr = QCoreApplication::translate("SendResultParams", "模板占位符 {%1}：这一件有 %2 个值，模板里只能放一个值的字段——改填单值字段（只是排第 1 的）；逐个发出暂不支持")
                            .arg(strName).arg(vals.size());
            }
            return false;  // 20261031 ZJH 整条失败
        }
        // 20261031 ZJH 字段在但没有值
        if (vals.isEmpty()) {
            // 20261031 ZJH 缺字段整条失败
            if (onMissing == SendOnMissing::Fail) {
                // 20261031 ZJH 原因：字段为空
                if (pErr) *pErr = QCoreApplication::translate("SendResultParams", "模板占位符 {%1}：字段为空").arg(strName);
                return false;  // 20261031 ZJH 整条失败
            }
            continue;
        }
        const QVariant v = vals.first();  // 20261031 ZJH 只有一个值，取它
        // 20260913 ZJH 字符串类字段（读码结果、OCR 文本）原样出，不套数值格式；
        // 数值才按 numberFormat 格式化。两者混在一条报文里是常态（件号 + 尺寸）
        if (v.typeId() == QMetaType::QString || v.typeId() == QMetaType::QByteArray) {
            out += v.toString();  // 20261031 ZJH 文字原样写
        } else {                  // 20261031 ZJH 其余按数值格式化
            bool bOk = false;     // 20261031 ZJH 能不能转成数
            const double d = v.toDouble(&bOk);  // 20261031 ZJH 转成数
            // 20261031 ZJH 能转就按数值格式写，转不了就原样写文字
            out += bOk ? QString::asprintf(strNumberFormat.toUtf8().constData(), d) : v.toString();
        }
    }
    out += strTemplate.mid(nLast);  // 20261031 ZJH 最后一个占位符之后的原文照抄
    *pOut = out;                    // 20261031 ZJH 交出展开结果
    return true;                    // 20261031 ZJH 展开成功
}

// 20261031 ZJH 参数规格表：五个参数逐个声明。只在第一次调用时建一次
const QVector<abi::ParamSpec>& SendResultParams::specs() {
    static const QVector<abi::ParamSpec> vec = [] {  // 20261031 ZJH 函数内静态量，首次调用时由下面的 lambda 建好
        QVector<abi::ParamSpec> v;                   // 20261031 ZJH 按界面显示顺序收集各参数规格
        {
            abi::ParamSpec s;                        // 20261031 ZJH 通道参数
            s.strKey = QStringLiteral("channel");    // 20261031 ZJH 键名，方案文件里存这个
            s.strLabel = QStringLiteral("通道");       // 20261031 ZJH 属性表上显示的名字
            s.tier = abi::ParamTier::Field;          // 20261031 ZJH 列在属性表的「现场」档
            s.strGroup = QStringLiteral("目标");       // 20261031 ZJH 归在「目标」组
            s.type = abi::ParamType::Text;           // 20261031 ZJH 纯文本，填通道名
            s.varDefault = QString();                // 20261031 ZJH 缺省空（运行时报配置错）
            // 20261101 ZJH P2 追加（主控 11-01）：通道改在工具面板下拉里选——悬停说清选什么、没有去哪儿加；起止符与校验仍归通道
            s.strTip = QStringLiteral("往哪个通道发：在工具面板的下拉里选能发报文的通道（文本 / ASCII），没有就要在方案文件的通信配置里加。起止符与校验由该通道的协议设定决定");
            v.push_back(s);  // 20261031 ZJH 通道入表
        }
        {
            abi::ParamSpec s;  // 20261031 ZJH 报文模板参数
            s.strKey = QStringLiteral("template");  // 20261031 ZJH 键名，方案文件里存这个
            s.strLabel = QStringLiteral("报文模板");    // 20261031 ZJH 属性表上显示的名字
            s.tier = abi::ParamTier::Field;         // 20261031 ZJH 列在属性表的「现场」档
            s.strGroup = QStringLiteral("内容");      // 20261031 ZJH 归在「内容」组
            s.type = abi::ParamType::Text;          // 20261031 ZJH 纯文本，含占位符
            s.varDefault = QString();               // 20261031 ZJH 缺省空（运行时报配置错）
            // 20261031 ZJH 提示：占位符与内建，附一个例子
            s.strTip = QStringLiteral("占位符 {节点.字段}；内建 {station} {seq} {partNo} {result}。"
                                      "例：R,{station},{result},{找圆1.diameter}");
            v.push_back(s);  // 20261031 ZJH 报文模板入表
        }
        {
            abi::ParamSpec s;  // 20261031 ZJH 数值格式参数
            s.strKey = QStringLiteral("numberFormat");  // 20261031 ZJH 键名，方案文件里存这个
            s.strLabel = QStringLiteral("数值格式");        // 20261031 ZJH 属性表上显示的名字
            s.tier = abi::ParamTier::Expert;            // 20261031 ZJH 列在属性表的「专家」档
            s.strGroup = QStringLiteral("内容");          // 20261031 ZJH 归在「内容」组
            s.type = abi::ParamType::Text;              // 20261031 ZJH 纯文本，printf 格式串
            s.varDefault = QStringLiteral("%.3f");      // 20261031 ZJH 缺省三位小数
            s.strTip = QStringLiteral("printf 风格。字符串类字段（读码、OCR）不受它影响");  // 20261031 ZJH 提示：只管数值字段
            v.push_back(s);  // 20261031 ZJH 数值格式入表
        }
        {
            abi::ParamSpec s;  // 20261031 ZJH 结束符参数
            s.strKey = QStringLiteral("terminator");  // 20261031 ZJH 键名，方案文件里存这个
            s.strLabel = QStringLiteral("结束符");       // 20261031 ZJH 属性表上显示的名字
            s.tier = abi::ParamTier::Field;           // 20261031 ZJH 列在属性表的「现场」档
            s.strGroup = QStringLiteral("内容");        // 20261031 ZJH 归在「内容」组
            s.type = abi::ParamType::Enum;            // 20261031 ZJH 下拉枚举
            s.varDefault = QStringLiteral("CR");      // 20261031 ZJH 缺省 CR
            s.lstEnumText = kTermText;                // 20261031 ZJH 下拉的显示文字
            s.lstEnumValue = kTermValue;              // 20261031 ZJH 下拉的取值
            v.push_back(s);  // 20261031 ZJH 结束符入表
        }
        {
            abi::ParamSpec s;  // 20261031 ZJH 缺字段策略参数
            s.strKey = QStringLiteral("onMissing");  // 20261031 ZJH 键名，方案文件里存这个
            s.strLabel = QStringLiteral("字段缺失时");    // 20261031 ZJH 属性表上显示的名字
            s.tier = abi::ParamTier::Expert;         // 20261031 ZJH 列在属性表的「专家」档
            s.strGroup = QStringLiteral("内容");       // 20261031 ZJH 归在「内容」组
            s.type = abi::ParamType::Enum;           // 20261031 ZJH 下拉枚举
            s.varDefault = QStringLiteral("fail");   // 20261031 ZJH 缺省整条失败
            s.lstEnumText = kMissText;               // 20261031 ZJH 下拉的显示文字
            s.lstEnumValue = kMissValue;             // 20261031 ZJH 下拉的取值
            v.push_back(s);  // 20261031 ZJH 缺字段策略入表
        }
        return v;            // 20261031 ZJH 交回建好的规格表
    }();
    return vec;              // 20261031 ZJH 交回静态规格表
}

// 20261031 ZJH 装参数：直接按键取值（不校验、恒接受），缺键用缺省
bool SendResultParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    Q_UNUSED(pErr);  // 20261031 ZJH 不会拒绝，用不到原因出参
    m_strChannel      = params.value(QStringLiteral("channel")).toString().trimmed();  // 20261031 ZJH 通道名（去首尾空白）
    m_strTemplate     = params.value(QStringLiteral("template")).toString();           // 20261031 ZJH 报文模板原文
    // 20261031 ZJH 数值格式，缺键用三位小数
    m_strNumberFormat = params.value(QStringLiteral("numberFormat"), QStringLiteral("%.3f")).toString();
    // 20261031 ZJH 结束符，缺键用 CR
    m_terminator      = termFromText(params.value(QStringLiteral("terminator"), QStringLiteral("CR")).toString());
    // 20261031 ZJH 缺字段策略：只有 empty 是替成空串，其余都是整条失败
    m_onMissing       = params.value(QStringLiteral("onMissing"), QStringLiteral("fail")).toString()
                                == QLatin1String("empty") ? SendOnMissing::Empty : SendOnMissing::Fail;
    if (m_strNumberFormat.trimmed().isEmpty()) m_strNumberFormat = QStringLiteral("%.3f");  // 20261031 ZJH 格式留空时退回三位小数
    return true;  // 20261031 ZJH 恒接受
}

// 20261031 ZJH 参数写进方案 JSON：五个键
void SendResultParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("channel"), m_strChannel);  // 20261031 ZJH 通道名
    o.insert(QStringLiteral("template"), m_strTemplate);  // 20261031 ZJH 报文模板
    o.insert(QStringLiteral("numberFormat"), m_strNumberFormat);  // 20261031 ZJH 数值格式
    // 20261031 ZJH 结束符按取值文字写（枚举下标对应取值表）
    o.insert(QStringLiteral("terminator"), kTermValue[static_cast<int>(m_terminator)].toString());
    // 20261031 ZJH 缺字段策略写成 empty / fail
    o.insert(QStringLiteral("onMissing"),
             m_onMissing == SendOnMissing::Empty ? QStringLiteral("empty") : QStringLiteral("fail"));
}

// 20261031 ZJH 从方案 JSON 装回：与 fromSet 同一套取值规则（缺键用缺省）
void SendResultParams::fromJson(const QJsonObject& o) {
    m_strChannel      = o.value(QStringLiteral("channel")).toString().trimmed();  // 20261031 ZJH 通道名（去首尾空白）
    m_strTemplate     = o.value(QStringLiteral("template")).toString();           // 20261031 ZJH 报文模板原文
    // 20261031 ZJH 数值格式，缺键用三位小数
    m_strNumberFormat = o.value(QStringLiteral("numberFormat")).toString(QStringLiteral("%.3f"));
    // 20261031 ZJH 结束符，缺键用 CR
    m_terminator      = termFromText(o.value(QStringLiteral("terminator")).toString(QStringLiteral("CR")));
    // 20261031 ZJH 缺字段策略：只有 empty 是替成空串
    m_onMissing       = o.value(QStringLiteral("onMissing")).toString(QStringLiteral("fail"))
                                == QLatin1String("empty") ? SendOnMissing::Empty : SendOnMissing::Fail;
    if (m_strNumberFormat.trimmed().isEmpty()) m_strNumberFormat = QStringLiteral("%.3f");  // 20261031 ZJH 格式留空时退回三位小数
}

}   // namespace quartz::tools
