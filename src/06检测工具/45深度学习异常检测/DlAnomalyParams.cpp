#include "DlAnomalyParams.h"
#include "ToolHelpers.h"   // 20260930 ZJH spec() / validateParams() 的唯一出处

namespace quartz::tools {

const QVector<abi::ParamSpec>& DlAnomalyParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        dl::DlCommonParams::appendSpecs(v);   // 交付包、设备、检测区域、检测框、输入图
        // 键叫 scoreMax：判定页与运行画面的「改限」按「检查项来源字段 + Max」找判定档参数（异常分数的来源字段是 score）
        abi::ParamSpec thr = spec("scoreMax", "异常阈值", T::Judge, "判定", P::Double, 0.0);
        thr.varMin = 0.0; thr.varMax = 1e9; thr.nDecimals = 6;   // 分数常在 0.2 ~ 1 之间，线要细到小数点后几位
        thr.strTip = QStringLiteral("异常分数大于它判 NG（相等算合格）。**0 = 用交付包里的阈值**（姊妹项目按样本分数标定的那条线）；"
                                    "包里没有又没填就报错不跑——分数的量纲是模型自己的，不能瞎定一条线");
        v.push_back(thr);
        return v;
    }();
    return s_vecSpecs;
}

bool DlAnomalyParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet c = params;   // 校验会钳位与填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "DlAnomaly", pCorrections)) return false;
    m_common.read(c);
    m_dThreshold = c.value(QStringLiteral("scoreMax")).toDouble();
    return true;
}

void DlAnomalyParams::toJson(QJsonObject& o) const {
    m_common.toJson(o);
    o.insert(QStringLiteral("scoreMax"), m_dThreshold);
}

void DlAnomalyParams::fromJson(const QJsonObject& o) {
    QString strErr;
    fromSet(abi::ParamSet::fromJson(o), &strErr);   // 缺键填缺省、越界钳位，与界面改参同一条路
}

}   // namespace quartz::tools
