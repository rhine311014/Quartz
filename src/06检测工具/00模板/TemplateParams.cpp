#include "TemplateParams.h"
#include "ToolHelpers.h"   // 20260914 ZJH validateParams 的唯一出处

namespace quartz::tools {

const QVector<abi::ParamSpec>& TemplateParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        abi::ParamSpec delay;
        delay.strKey = QStringLiteral("delayMs");
        delay.strLabel = QStringLiteral("模拟耗时");
        delay.tier = abi::ParamTier::Expert;
        delay.strGroup = QStringLiteral("调试");
        delay.type = abi::ParamType::Int;
        delay.varDefault = 0;
        delay.varMin = 0;
        delay.varMax = 1000;
        delay.strSuffix = QStringLiteral("ms");
        delay.strTip = QStringLiteral("运行时睡这么久，用来验证工位耗时统计");
        abi::ParamSpec fail;
        fail.strKey = QStringLiteral("simulateFail");
        fail.strLabel = QStringLiteral("模拟失败");
        fail.tier = abi::ParamTier::Expert;
        fail.strGroup = QStringLiteral("调试");
        fail.type = abi::ParamType::Bool;
        fail.varDefault = false;
        return QVector<abi::ParamSpec>{delay, fail};
    }();
    return s_vecSpecs;
}

bool TemplateParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet checked = params;   // 20260903 ZJH 校验会钳制与填缺省，在副本上做
    if (!validateParams(specs(), checked, pErr, "Template", pCorrections)) return false;
    m_nDelayMs = checked.value(QStringLiteral("delayMs")).toInt();
    m_bSimulateFail = checked.value(QStringLiteral("simulateFail")).toBool();
    return true;
}

void TemplateParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("delayMs"), m_nDelayMs);
    o.insert(QStringLiteral("simulateFail"), m_bSimulateFail);
}

void TemplateParams::fromJson(const QJsonObject& o) {
    m_nDelayMs = o.value(QStringLiteral("delayMs")).toInt(0);
    m_bSimulateFail = o.value(QStringLiteral("simulateFail")).toBool(false);
}

}
