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
        row.format = plcFormatFromText(o.value(QStringLiteral("format")).toString(QStringLiteral("u16")));
        row.order  = plcOrderFromText(o.value(QStringLiteral("wordOrder")).toString(QStringLiteral("highFirst")));
        row.dScale = o.value(QStringLiteral("scale")).toDouble(1.0);
        if (!std::isfinite(row.dScale) || row.dScale == 0.0) {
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
