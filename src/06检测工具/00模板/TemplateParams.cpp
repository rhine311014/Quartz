#include "TemplateParams.h"
#include "ToolHelpers.h"   // 20260914 ZJH validateParams 的唯一出处

namespace quartz::tools {

// 20261031 ZJH 本算子的参数规格表，进程内只建一次
const QVector<abi::ParamSpec>& TemplateParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时由下面的 lambda 构造，之后复用
        abi::ParamSpec delay;  // 20261031 ZJH 「模拟耗时」参数
        delay.strKey = QStringLiteral("delayMs");           // 20261031 ZJH 参数键
        delay.strLabel = QStringLiteral("模拟耗时");            // 20261031 ZJH 界面显示名
        delay.tier = abi::ParamTier::Expert;                // 20261031 ZJH 专家档：现场一般用不着
        delay.strGroup = QStringLiteral("调试");              // 20261031 ZJH 归在「调试」组
        delay.type = abi::ParamType::Int;                   // 20261031 ZJH 整数
        delay.varDefault = 0;  // 20261031 ZJH 缺省不睡
        delay.varMin = 0;      // 20261031 ZJH 下限 0
        delay.varMax = 1000;   // 20261031 ZJH 上限 1000 ms
        delay.strSuffix = QStringLiteral("ms");  // 20261031 ZJH 单位后缀
        delay.strTip = QStringLiteral("运行时睡这么久，用来验证工位耗时统计");  // 20261031 ZJH 悬停说明
        abi::ParamSpec fail;                     // 20261031 ZJH 「模拟失败」参数
        fail.strKey = QStringLiteral("simulateFail");         // 20261031 ZJH 参数键
        fail.strLabel = QStringLiteral("模拟失败");               // 20261031 ZJH 界面显示名
        fail.tier = abi::ParamTier::Expert;                   // 20261031 ZJH 专家档
        fail.strGroup = QStringLiteral("调试");                 // 20261031 ZJH 归在「调试」组
        fail.type = abi::ParamType::Bool;                     // 20261031 ZJH 开关
        fail.varDefault = false;  // 20261031 ZJH 缺省不模拟失败
        return QVector<abi::ParamSpec>{delay, fail};          // 20261031 ZJH 两条规格按界面显示顺序
    }();
    return s_vecSpecs;            // 20261031 ZJH 交回静态规格表
}

// 20261031 ZJH 校验并读进成员，校验不过时成员一个都不改
bool TemplateParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet checked = params;   // 20260903 ZJH 校验会钳制与填缺省，在副本上做
    if (!validateParams(specs(), checked, pErr, "Template", pCorrections)) return false;  // 20261031 ZJH 统一入口校验：越界钳位落日志，被拒就原样返回
    m_nDelayMs = checked.value(QStringLiteral("delayMs")).toInt();                        // 20261031 ZJH 模拟耗时
    m_bSimulateFail = checked.value(QStringLiteral("simulateFail")).toBool();             // 20261031 ZJH 模拟失败开关
    return true;  // 20261031 ZJH 校验通过并已读入
}

// 20261031 ZJH 成员写回 JSON，键与规格一致
void TemplateParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("delayMs"), m_nDelayMs);  // 20261031 ZJH 模拟耗时
    o.insert(QStringLiteral("simulateFail"), m_bSimulateFail);  // 20261031 ZJH 模拟失败开关
}

// 20261031 ZJH 从 JSON 读回成员，缺键按缺省
void TemplateParams::fromJson(const QJsonObject& o) {
    m_nDelayMs = o.value(QStringLiteral("delayMs")).toInt(0);  // 20261031 ZJH 缺键按 0
    m_bSimulateFail = o.value(QStringLiteral("simulateFail")).toBool(false);  // 20261031 ZJH 缺键按关
}

}
