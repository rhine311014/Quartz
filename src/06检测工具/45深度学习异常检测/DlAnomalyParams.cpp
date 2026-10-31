#include "DlAnomalyParams.h"
#include "ToolHelpers.h"   // 20260930 ZJH spec() / validateParams() 的唯一出处

namespace quartz::tools {

// 20261031 ZJH 异常检测节点的参数规格：共用的模型 / 区域参数，加异常阈值
const QVector<abi::ParamSpec>& DlAnomalyParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时建一次，之后共用
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 短别名，下面写规格省字
        QVector<abi::ParamSpec> v;            // 20261031 ZJH 逐个追加的规格
        dl::DlCommonParams::appendSpecs(v);   // 交付包、设备、检测区域、检测框、输入图
        // 键叫 scoreMax：判定页与运行画面的「改限」按「检查项来源字段 + Max」找判定档参数（异常分数的来源字段是 score）
        abi::ParamSpec thr = spec("scoreMax", "异常阈值", T::Judge, "判定", P::Double, 0.0);
        thr.varMin = 0.0; thr.varMax = 1e9; thr.nDecimals = 6;   // 分数常在 0.2 ~ 1 之间，线要细到小数点后几位
        // 20261031 ZJH 提示：分数大于阈值判 NG，0 用包里的，包里也没有就报错
        thr.strTip = QStringLiteral("异常分数大于它判 NG（相等算合格）。**0 = 用交付包里的阈值**（姊妹项目按样本分数标定的那条线）；"
                                    "包里没有又没填就报错不跑——分数的量纲是模型自己的，不能瞎定一条线");
        v.push_back(thr);  // 20261031 ZJH 异常阈值入表
        return v;          // 20261031 ZJH 交给静态变量保存
    }();
    return s_vecSpecs;     // 20261031 ZJH 返回全进程共用的规格表
}

// 20261031 ZJH 校验参数集并装进成员。pCorrections 收钳位记录，校验不过返回假
bool DlAnomalyParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet c = params;   // 校验会钳位与填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "DlAnomaly", pCorrections)) return false;  // 20261031 ZJH 校验不过就不动成员
    m_common.read(c);           // 20261031 ZJH 读共用的模型、设备、区域与输入图
    m_dThreshold = c.value(QStringLiteral("scoreMax")).toDouble();                   // 20261031 ZJH 异常阈值，0 = 用交付包里的
    return true;                // 20261031 ZJH 装载成功
}

// 20261031 ZJH 参数写成 JSON，键与规格表一致
void DlAnomalyParams::toJson(QJsonObject& o) const {
    m_common.toJson(o);  // 20261031 ZJH 共用参数先写
    o.insert(QStringLiteral("scoreMax"), m_dThreshold);  // 20261031 ZJH 异常阈值
}

// 20261031 ZJH 从存盘 JSON 恢复参数
void DlAnomalyParams::fromJson(const QJsonObject& o) {
    QString strErr;  // 20261031 ZJH 收校验原因，读盘这里不往外报
    fromSet(abi::ParamSet::fromJson(o), &strErr);   // 缺键填缺省、越界钳位，与界面改参同一条路
}

}   // namespace quartz::tools
