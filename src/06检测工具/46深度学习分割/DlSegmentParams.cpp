#include "DlSegmentParams.h"
#include "ToolHelpers.h"   // 20260930 ZJH spec() / validateParams() 的唯一出处

namespace quartz::tools {

// 20261031 ZJH 分割节点的参数规格：共用的模型 / 区域参数，加最小区域与缺陷面积上限
const QVector<abi::ParamSpec>& DlSegmentParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时建一次，之后共用
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 短别名，下面写规格省字
        QVector<abi::ParamSpec> v;            // 20261031 ZJH 逐个追加的规格
        dl::DlCommonParams::appendSpecs(v);   // 交付包、设备、检测区域、检测框、输入图
        // 20261031 ZJH 最小区域：现场档，归「筛选」组，缺省 0
        abi::ParamSpec minReg = spec("minRegion", "最小区域", T::Field, "筛选", P::Double, 0.0);
        // 20261031 ZJH 取值 0 起、上不限，一位小数，单位平方像素
        minReg.varMin = 0.0; minReg.varMax = 1e9; minReg.nDecimals = 1; minReg.strSuffix = QStringLiteral("px2");
        // 20261031 ZJH 提示：小块不计，按原图像素算
        minReg.strTip = QStringLiteral("比它小的连通块不计（碎点、噪声），按原图像素算。"
                                       "模型输入比原图小时，模型上的一个像素在原图上就是一小块，碎点起步就有好几个像素");
        v.push_back(minReg);  // 20261031 ZJH 最小区域入表
        // 键叫 classAreasMax：「改限」按「检查项来源字段 + Max」找判定档参数（各类面积的来源字段是 classAreas），改哪一类都写这一个上限
        // 20261031 ZJH 缺陷面积上限：判定档，缺省 0
        abi::ParamSpec areaMax = spec("classAreasMax", "缺陷面积上限", T::Judge, "判定", P::Double, 0.0);
        // 20261031 ZJH 取值 0 起、上不限，一位小数，单位平方像素
        areaMax.varMin = 0.0; areaMax.varMax = 1e9; areaMax.nDecimals = 1; areaMax.strSuffix = QStringLiteral("px2");
        // 20261031 ZJH 提示：一个上限管全部缺陷类，0 = 一个缺陷像素都不许有
        areaMax.strTip = QStringLiteral("每个缺陷类的面积都不许超过它（一个上限管全部缺陷类，第 0 类是背景不计）。"
                                        "缺省 0 = 一个缺陷像素都不许有；允许小瑕疵就调大，同时配合「最小区域」滤碎点");
        v.push_back(areaMax);  // 20261031 ZJH 缺陷面积上限入表
        return v;              // 20261031 ZJH 交给静态变量保存
    }();
    return s_vecSpecs;         // 20261031 ZJH 返回全进程共用的规格表
}

// 20261031 ZJH 校验参数集并装进成员。pCorrections 收钳位记录，校验不过返回假
bool DlSegmentParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet c = params;   // 校验会钳位与填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "DlSegment", pCorrections)) return false;  // 20261031 ZJH 校验不过就不动成员
    m_common.read(c);           // 20261031 ZJH 读共用的模型、设备、区域与输入图
    m_dMinRegion = c.value(QStringLiteral("minRegion")).toDouble();                  // 20261031 ZJH 最小区域（平方像素）
    m_dAreaMax = c.value(QStringLiteral("classAreasMax")).toDouble();                // 20261031 ZJH 缺陷面积上限（平方像素）
    return true;                // 20261031 ZJH 装载成功
}

// 20261031 ZJH 参数写成 JSON，键与规格表一致
void DlSegmentParams::toJson(QJsonObject& o) const {
    m_common.toJson(o);  // 20261031 ZJH 共用参数先写
    o.insert(QStringLiteral("minRegion"), m_dMinRegion);  // 20261031 ZJH 最小区域
    o.insert(QStringLiteral("classAreasMax"), m_dAreaMax);  // 20261031 ZJH 缺陷面积上限
}

// 20261031 ZJH 从存盘 JSON 恢复参数
void DlSegmentParams::fromJson(const QJsonObject& o) {
    QString strErr;  // 20261031 ZJH 收校验原因，读盘这里不往外报
    fromSet(abi::ParamSet::fromJson(o), &strErr);   // 缺键填缺省、越界钳位，与界面改参同一条路
}

}   // namespace quartz::tools
