#include "DlClassifyParams.h"
#include "ToolHelpers.h"   // 20260930 ZJH spec() / validateParams() 的唯一出处
#include <QRegularExpression>

namespace quartz::tools {

namespace {
// 20260930 ZJH 合格类别按逗号 / 顿号 / 分号（中英文都认）拆开；不按空格拆——英文类别名里可能有空格
QStringList splitClassNames(const QString& strText) {
    QStringList lst;  // 20261031 ZJH 拆出的类别名，去重并保持原序
    // 20261031 ZJH 按中英文逗号、顿号、分号与换行切开，空段丢掉
    for (const QString& s : strText.split(QRegularExpression(QStringLiteral("[,，、;；\\n]")), Qt::SkipEmptyParts)) {
        const QString strName = s.trimmed();  // 20261031 ZJH 去首尾空白
        if (!strName.isEmpty() && !lst.contains(strName)) lst << strName;  // 20261031 ZJH 非空且没出现过才收
    }
    return lst;  // 20261031 ZJH 拆好的合格类别
}
}   // namespace

// 20261031 ZJH 分类节点的参数规格：共用的模型 / 区域参数，加两个判定参数
const QVector<abi::ParamSpec>& DlClassifyParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时建一次，之后共用
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 短别名，下面写规格省字
        QVector<abi::ParamSpec> v;            // 20261031 ZJH 逐个追加的规格
        dl::DlCommonParams::appendSpecs(v);   // 交付包、设备、检测区域、检测框、输入图
        // 20261031 ZJH 合格类别：判定档文本，缺省空
        abi::ParamSpec ok = spec("okClasses", "合格类别", T::Judge, "判定", P::Text, QString());
        // 20261031 ZJH 提示：逗号或顿号隔开，留空就用包里的第一个类别
        ok.strTip = QStringLiteral("判成这些类别才算合格，几个类别用逗号或顿号隔开。**留空 = 包里的第一个类别**"
                                   "（姊妹项目的惯例：良品排在最前）。名字照交付包里的写");
        v.push_back(ok);  // 20261031 ZJH 合格类别入表
        // 20261031 ZJH 置信度下限：判定档小数，缺省 0
        abi::ParamSpec conf = spec("confidenceMin", "置信度下限", T::Judge, "判定", P::Double, 0.0);
        conf.varMin = 0.0; conf.varMax = 1.0; conf.nDecimals = 3;  // 20261031 ZJH 取值 0 到 1，界面显示三位小数
        // 20261031 ZJH 提示：0 只看类别，调高可挡住拿不准的合格
        conf.strTip = QStringLiteral("模型对判出来的那一类有多大把握（0 ~ 1）。0 = 只看类别；"
                                     "要把「拿不准的合格」也挡下来就调高，比如 0.9");
        v.push_back(conf);  // 20261031 ZJH 置信度下限入表
        return v;           // 20261031 ZJH 交给静态变量保存
    }();
    return s_vecSpecs;      // 20261031 ZJH 返回全进程共用的规格表
}

// 20261031 ZJH 校验参数集并装进成员。pCorrections 收钳位记录，校验不过返回假
bool DlClassifyParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet c = params;   // 校验会钳位与填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "DlClassify", pCorrections)) return false;  // 20261031 ZJH 校验不过（如枚举不认）就不动成员
    m_common.read(c);           // 20261031 ZJH 读共用的模型、设备、区域与输入图
    m_strOkClasses = c.value(QStringLiteral("okClasses")).toString();                 // 20261031 ZJH 合格类别原文照存
    m_lstOkClasses = splitClassNames(m_strOkClasses);  // 20261031 ZJH 拆成名字列表，运行时比对用
    m_dConfidenceMin = c.value(QStringLiteral("confidenceMin")).toDouble();           // 20261031 ZJH 置信度下限（已钳在 0..1）
    return true;  // 20261031 ZJH 装载成功
}

// 20261031 ZJH 参数写成 JSON，键与规格表一致
void DlClassifyParams::toJson(QJsonObject& o) const {
    m_common.toJson(o);  // 20261031 ZJH 共用参数先写
    o.insert(QStringLiteral("okClasses"), m_strOkClasses);  // 20261031 ZJH 合格类别写原文
    o.insert(QStringLiteral("confidenceMin"), m_dConfidenceMin);  // 20261031 ZJH 置信度下限
}

// 20261031 ZJH 从存盘 JSON 恢复参数
void DlClassifyParams::fromJson(const QJsonObject& o) {
    QString strErr;  // 20261031 ZJH 收校验原因，读盘这里不往外报
    fromSet(abi::ParamSet::fromJson(o), &strErr);   // 缺键填缺省、越界钳位，与界面改参同一条路
}

}   // namespace quartz::tools
