// 20260913 ZJH M4-P5 Task16：PLC 写参数实现
#include "PlcWriteParams.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

namespace {
const QStringList  kMissText  = {QStringLiteral("整条失败"), QStringLiteral("补零继续")};
const QVariantList kMissValue = {QStringLiteral("fail"), QStringLiteral("zero")};
}   // namespace

bool PlcWriteParams::parseRows(const QString& strJson, QVector<PlcWriteRow>* pOut, QString* pErr) {
    if (!pOut) return false;
    pOut->clear();

    const QString s = strJson.trimmed();
    if (s.isEmpty()) return true;   // 20260913 ZJH 空文本等同空表，写零个字，不算错

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(s.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError) {
        // 20260913 ZJH 文案带**偏移量**：rows 是用户手敲的 JSON，只说「格式错」找不到是哪个字符
        if (pErr) {
            *pErr = QCoreApplication::translate("PlcWriteParams", "映射表不是合法 JSON（第 %1 个字符附近）：%2")
                        .arg(err.offset).arg(err.errorString());
        }
        return false;
    }
    if (!doc.isArray()) {
        if (pErr) *pErr = QCoreApplication::translate("PlcWriteParams", "映射表必须是数组，形如 [{\"key\":\"节点.字段\",...}]");
        return false;
    }

    const QJsonArray arr = doc.array();
    for (int i = 0; i < arr.size(); ++i) {
        if (!arr[i].isObject()) {
            if (pErr) *pErr = QCoreApplication::translate("PlcWriteParams", "映射表第 %1 行不是对象").arg(i + 1);
            return false;
        }
        const QJsonObject o = arr[i].toObject();
        PlcWriteRow row;
        row.strKey = o.value(QStringLiteral("key")).toString().trimmed();
        if (row.strKey.isEmpty()) {
            if (pErr) *pErr = QCoreApplication::translate("PlcWriteParams", "映射表第 %1 行缺少 key").arg(i + 1);
            return false;
        }
        // 20261029 ZJH 审核 S7：缺键才取缺省（u16 / highFirst）；有键但不认识（大小写、别名、不是字符串）整表拒绝并点名。
        // 原来认不出就静默回落成 u16——32 位的一行只占 1 个字，这一行之后每一行整体前移一个寄存器写进 PLC，而状态还是 Ok
        const QJsonValue valFormat = o.value(QStringLiteral("format"));   // 20261029 ZJH 这一行写的 format（可能缺）
        // 20261029 ZJH 有这个键：原文必须在白名单里（非字符串的值按它的文字形式点名）
        if (!valFormat.isUndefined()) {
            const QString strFormat = valFormat.isString() ? valFormat.toString() : valFormat.toVariant().toString();   // 20261029 ZJH 原文
            // 20261029 ZJH 不是字符串或不认识：拒绝，文案点名第几行、写的是什么、只认哪几个
            if (!valFormat.isString() || !plcFormatKnown(strFormat)) {
                if (pErr) *pErr = QCoreApplication::translate("PlcWriteParams", "映射表第 %1 行的 format「%2」不认识，只认 u16 / s16 / u32 / s32 / f32（区分大小写）").arg(i + 1).arg(strFormat);
                return false;   // 20261029 ZJH 配置错：一个字都不写
            }
        }
        row.format = plcFormatFromText(valFormat.toString(QStringLiteral("u16")));   // 20261029 ZJH 走到这里：缺键取 u16，有键必认识
        const QJsonValue valOrder = o.value(QStringLiteral("wordOrder"));   // 20261029 ZJH 这一行写的字序（可能缺）
        // 20261029 ZJH 有这个键：原文必须在白名单里
        if (!valOrder.isUndefined()) {
            const QString strOrder = valOrder.isString() ? valOrder.toString() : valOrder.toVariant().toString();   // 20261029 ZJH 原文
            // 20261029 ZJH 不是字符串或不认识：拒绝并点名
            if (!valOrder.isString() || !plcOrderKnown(strOrder)) {
                if (pErr) *pErr = QCoreApplication::translate("PlcWriteParams", "映射表第 %1 行的 wordOrder「%2」不认识，只认 highFirst / lowFirst（区分大小写）").arg(i + 1).arg(strOrder);
                return false;   // 20261029 ZJH 配置错：一个字都不写
            }
        }
        row.order  = plcOrderFromText(valOrder.toString(QStringLiteral("highFirst")));   // 20261029 ZJH 缺键取 highFirst，有键必认识
        row.dScale = o.value(QStringLiteral("scale")).toDouble(1.0);
        // 20261029 ZJH 全仓审核相邻问题：判定改走 abi::plcScaleUsable（编辑期体检同一份）
        if (!abi::plcScaleUsable(row.dScale)) {
            // 20260913 ZJH 乘数为 0 会把每个读数都压成 0 写进 PLC——那是「看着成功的错」，必须拦
            if (pErr) *pErr = QCoreApplication::translate("PlcWriteParams", "映射表第 %1 行的 scale 为 %2，必须是非零有限值").arg(i + 1).arg(row.dScale);
            return false;
        }
        pOut->append(row);
    }
    return true;
}

const QVector<abi::ParamSpec>& PlcWriteParams::specs() {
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
            s.strTip = QStringLiteral("方案 comm 段里定义的通道名");
            v.push_back(s);
        }
        {
            abi::ParamSpec s;
            s.strKey = QStringLiteral("address");
            s.strLabel = QStringLiteral("起始地址");
            s.tier = abi::ParamTier::Field;
            s.strGroup = QStringLiteral("目标");
            s.type = abi::ParamType::Int;
            s.varDefault = 0;
            s.varMin = 0;
            s.varMax = 65535;
            v.push_back(s);
        }
        {
            abi::ParamSpec s;
            s.strKey = QStringLiteral("rows");
            s.strLabel = QStringLiteral("输出分配表");
            s.tier = abi::ParamTier::Field;
            s.strGroup = QStringLiteral("映射");
            s.type = abi::ParamType::Text;
            s.varDefault = QStringLiteral("[]");
            s.strTip = QStringLiteral(R"(JSON 数组，按顺序占用寄存器。例：)"
                                      R"([{"key":"找圆1.diameter","format":"s32","scale":100}])");
            v.push_back(s);
        }
        {
            abi::ParamSpec s;
            s.strKey = QStringLiteral("onMissing");
            s.strLabel = QStringLiteral("字段缺失时");
            s.tier = abi::ParamTier::Expert;
            s.strGroup = QStringLiteral("映射");
            s.type = abi::ParamType::Enum;
            s.varDefault = QStringLiteral("fail");
            s.lstEnumText = kMissText;
            s.lstEnumValue = kMissValue;
            s.strTip = QStringLiteral("上游节点失败时结果表里没有该字段。缺省整条失败——"
                                      "补零会让 PLC 收到一个看着正常的 0");
            v.push_back(s);
        }
        return v;
    }();
    return vec;
}

bool PlcWriteParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    Q_UNUSED(pErr);
    m_strChannel = params.value(QStringLiteral("channel")).toString().trimmed();
    m_nAddress   = params.value(QStringLiteral("address"), 0).toInt();
    m_strRows    = params.value(QStringLiteral("rows"), QStringLiteral("[]")).toString();
    m_onMissing  = params.value(QStringLiteral("onMissing"), QStringLiteral("fail")).toString()
                           == QLatin1String("zero") ? PlcOnMissing::Zero : PlcOnMissing::Fail;
    return true;
}

void PlcWriteParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("channel"), m_strChannel);
    o.insert(QStringLiteral("address"), m_nAddress);
    o.insert(QStringLiteral("rows"), m_strRows);
    o.insert(QStringLiteral("onMissing"),
             m_onMissing == PlcOnMissing::Zero ? QStringLiteral("zero") : QStringLiteral("fail"));
}

void PlcWriteParams::fromJson(const QJsonObject& o) {
    m_strChannel = o.value(QStringLiteral("channel")).toString().trimmed();
    m_nAddress   = o.value(QStringLiteral("address")).toInt(0);
    m_strRows    = o.value(QStringLiteral("rows")).toString(QStringLiteral("[]"));
    m_onMissing  = o.value(QStringLiteral("onMissing")).toString(QStringLiteral("fail"))
                           == QLatin1String("zero") ? PlcOnMissing::Zero : PlcOnMissing::Fail;
}

}   // namespace quartz::tools
