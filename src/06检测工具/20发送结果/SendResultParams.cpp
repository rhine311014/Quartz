// 20260913 ZJH M4-P5 Task17：发送结果参数与模板展开
#include "SendResultParams.h"
#include "ResultTable.h"
#include "RunContext.h"
#include "ToolContext.h"
#include <QRegularExpression>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

namespace {
const QStringList  kTermText  = {QStringLiteral("无"), QStringLiteral("CR (\\r)"),
                                 QStringLiteral("LF (\\n)"), QStringLiteral("CRLF (\\r\\n)")};
const QVariantList kTermValue = {QStringLiteral("none"), QStringLiteral("CR"),
                                 QStringLiteral("LF"), QStringLiteral("CRLF")};
const QStringList  kMissText  = {QStringLiteral("整条失败"), QStringLiteral("替成空串")};
const QVariantList kMissValue = {QStringLiteral("fail"), QStringLiteral("empty")};

SendTerminator termFromText(const QString& s) {
    if (s == QLatin1String("none")) return SendTerminator::None;
    if (s == QLatin1String("LF"))   return SendTerminator::Lf;
    if (s == QLatin1String("CRLF")) return SendTerminator::CrLf;
    return SendTerminator::Cr;
}
}   // namespace

QByteArray SendResultParams::terminatorBytes() const {
    switch (m_terminator) {
        case SendTerminator::None: return QByteArray();
        case SendTerminator::Lf:   return QByteArrayLiteral("\n");
        case SendTerminator::CrLf: return QByteArrayLiteral("\r\n");
        case SendTerminator::Cr:
        default:                   return QByteArrayLiteral("\r");
    }
}

bool expandSendTemplate(const QString& strTemplate, const abi::ToolContext& ctx,
                        const QString& strNumberFormat, SendOnMissing onMissing,
                        QString* pOut, QString* pErr) {
    if (!pOut) return false;
    // 20260913 ZJH 非贪婪匹配，不许跨越右花括号：`{a}x{b}` 必须切成两个占位符而不是一个
    static const QRegularExpression re(QStringLiteral(R"(\{([^{}]*)\})"));

    QString out;
    qsizetype nLast = 0;   // 20260929 ZJH 上一个占位符之后的位置（下一段原文的起点）；与 QString 下标同型
    QRegularExpressionMatchIterator it = re.globalMatch(strTemplate);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        out += strTemplate.mid(nLast, m.capturedStart() - nLast);
        nLast = m.capturedEnd();
        const QString strName = m.captured(1).trimmed();

        // ---- 四个内建 ----
        if (strName == QLatin1String("station")) { out += ctx.pRun->strStation; continue; }
        if (strName == QLatin1String("seq"))     { out += QString::number(ctx.pRun->nRunSeq); continue; }
        if (strName == QLatin1String("partNo")) {
            out += QString::number(ctx.frame() ? ctx.frame()->nPartNo : 0);
            continue;
        }
        if (strName == QLatin1String("result")) {
            // 20260913 ZJH 本切片**没有**工位级判定结果可读：那是 RunRecord::bOk，在全部算子跑完之后才定。
            // 这里的口径是「结果表里已发布的任何 ok 字段有没有为假的」，查不到任何判定字段时取 OK。
            // 这条限制写进 README 与验收记录的遗留清单——真正的工位判定要等 M4-T4 把发送挪到
            // 判定之后，或由判定算子把 ok 显式写进结果表
            bool bAllOk = true;
            for (const QString& strKey : ctx.table().scalarKeys()) {
                if (!strKey.endsWith(QLatin1String(".ok"))) continue;
                const QVariantList vals = ctx.table().scalar(strKey);
                if (!vals.isEmpty() && !vals.first().toBool()) { bAllOk = false; break; }
            }
            out += bAllOk ? QStringLiteral("OK") : QStringLiteral("NG");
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
        if (!ctx.table().hasScalar(strName)) {
            if (onMissing == SendOnMissing::Fail) {
                if (pErr) {
                    *pErr = QCoreApplication::translate("SendResultParams", "模板占位符 {%1}：结果表里没有这个字段（上游节点是否失败？）")
                                .arg(strName);
                }
                return false;
            }
            continue;   // Empty：替成空串
        }
        const QVariantList vals = ctx.table().scalar(strName);
        // 20260928 ZJH ⑤a：多值字段（码文全部、一图多件的 rows……）**不取第一个**——原先静默发第 1 个值。整条不发、点名本件几个值；
        // 不看 onMissing：这是配置错（多值接到了模板里），不是上游没跑。把列表拼成一串发出是另一个需求（暂不支持）
        if (vals.size() > 1) {
            if (pErr) {
                *pErr = QCoreApplication::translate("SendResultParams", "模板占位符 {%1}：这一件有 %2 个值，模板里只能放一个值的字段——改填单值字段（只是排第 1 的）；逐个发出暂不支持")
                            .arg(strName).arg(vals.size());
            }
            return false;
        }
        if (vals.isEmpty()) {
            if (onMissing == SendOnMissing::Fail) {
                if (pErr) *pErr = QCoreApplication::translate("SendResultParams", "模板占位符 {%1}：字段为空").arg(strName);
                return false;
            }
            continue;
        }
        const QVariant v = vals.first();
        // 20260913 ZJH 字符串类字段（读码结果、OCR 文本）原样出，不套数值格式；
        // 数值才按 numberFormat 格式化。两者混在一条报文里是常态（件号 + 尺寸）
        if (v.typeId() == QMetaType::QString || v.typeId() == QMetaType::QByteArray) {
            out += v.toString();
        } else {
            bool bOk = false;
            const double d = v.toDouble(&bOk);
            out += bOk ? QString::asprintf(strNumberFormat.toUtf8().constData(), d) : v.toString();
        }
    }
    out += strTemplate.mid(nLast);
    *pOut = out;
    return true;
}

const QVector<abi::ParamSpec>& SendResultParams::specs() {
    static const QVector<abi::ParamSpec> vec = [] {
        QVector<abi::ParamSpec> v;
        {
            abi::ParamSpec s;
            s.strKey = QStringLiteral("channel");
            s.strLabel = QStringLiteral("通道");
            s.tier = abi::ParamTier::Field;
            s.strGroup = QStringLiteral("目标");
            s.type = abi::ParamType::Text;
            s.varDefault = QString();
            s.strTip = QStringLiteral("方案 comm 段里定义的通道名。起止符与校验由该通道的协议设定决定");
            v.push_back(s);
        }
        {
            abi::ParamSpec s;
            s.strKey = QStringLiteral("template");
            s.strLabel = QStringLiteral("报文模板");
            s.tier = abi::ParamTier::Field;
            s.strGroup = QStringLiteral("内容");
            s.type = abi::ParamType::Text;
            s.varDefault = QString();
            s.strTip = QStringLiteral("占位符 {节点.字段}；内建 {station} {seq} {partNo} {result}。"
                                      "例：R,{station},{result},{找圆1.diameter}");
            v.push_back(s);
        }
        {
            abi::ParamSpec s;
            s.strKey = QStringLiteral("numberFormat");
            s.strLabel = QStringLiteral("数值格式");
            s.tier = abi::ParamTier::Expert;
            s.strGroup = QStringLiteral("内容");
            s.type = abi::ParamType::Text;
            s.varDefault = QStringLiteral("%.3f");
            s.strTip = QStringLiteral("printf 风格。字符串类字段（读码、OCR）不受它影响");
            v.push_back(s);
        }
        {
            abi::ParamSpec s;
            s.strKey = QStringLiteral("terminator");
            s.strLabel = QStringLiteral("结束符");
            s.tier = abi::ParamTier::Field;
            s.strGroup = QStringLiteral("内容");
            s.type = abi::ParamType::Enum;
            s.varDefault = QStringLiteral("CR");
            s.lstEnumText = kTermText;
            s.lstEnumValue = kTermValue;
            v.push_back(s);
        }
        {
            abi::ParamSpec s;
            s.strKey = QStringLiteral("onMissing");
            s.strLabel = QStringLiteral("字段缺失时");
            s.tier = abi::ParamTier::Expert;
            s.strGroup = QStringLiteral("内容");
            s.type = abi::ParamType::Enum;
            s.varDefault = QStringLiteral("fail");
            s.lstEnumText = kMissText;
            s.lstEnumValue = kMissValue;
            v.push_back(s);
        }
        return v;
    }();
    return vec;
}

bool SendResultParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    Q_UNUSED(pErr);
    m_strChannel      = params.value(QStringLiteral("channel")).toString().trimmed();
    m_strTemplate     = params.value(QStringLiteral("template")).toString();
    m_strNumberFormat = params.value(QStringLiteral("numberFormat"), QStringLiteral("%.3f")).toString();
    m_terminator      = termFromText(params.value(QStringLiteral("terminator"), QStringLiteral("CR")).toString());
    m_onMissing       = params.value(QStringLiteral("onMissing"), QStringLiteral("fail")).toString()
                                == QLatin1String("empty") ? SendOnMissing::Empty : SendOnMissing::Fail;
    if (m_strNumberFormat.trimmed().isEmpty()) m_strNumberFormat = QStringLiteral("%.3f");
    return true;
}

void SendResultParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("channel"), m_strChannel);
    o.insert(QStringLiteral("template"), m_strTemplate);
    o.insert(QStringLiteral("numberFormat"), m_strNumberFormat);
    o.insert(QStringLiteral("terminator"), kTermValue[static_cast<int>(m_terminator)].toString());
    o.insert(QStringLiteral("onMissing"),
             m_onMissing == SendOnMissing::Empty ? QStringLiteral("empty") : QStringLiteral("fail"));
}

void SendResultParams::fromJson(const QJsonObject& o) {
    m_strChannel      = o.value(QStringLiteral("channel")).toString().trimmed();
    m_strTemplate     = o.value(QStringLiteral("template")).toString();
    m_strNumberFormat = o.value(QStringLiteral("numberFormat")).toString(QStringLiteral("%.3f"));
    m_terminator      = termFromText(o.value(QStringLiteral("terminator")).toString(QStringLiteral("CR")));
    m_onMissing       = o.value(QStringLiteral("onMissing")).toString(QStringLiteral("fail"))
                                == QLatin1String("empty") ? SendOnMissing::Empty : SendOnMissing::Fail;
    if (m_strNumberFormat.trimmed().isEmpty()) m_strNumberFormat = QStringLiteral("%.3f");
}

}   // namespace quartz::tools
