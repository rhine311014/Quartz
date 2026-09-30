#include "DlClassifyParams.h"
#include "ToolHelpers.h"   // 20260930 ZJH spec() / validateParams() 的唯一出处
#include <QRegularExpression>

namespace quartz::tools {

namespace {
// 20260930 ZJH 合格类别按逗号 / 顿号 / 分号（中英文都认）拆开；不按空格拆——英文类别名里可能有空格
QStringList splitClassNames(const QString& strText) {
    QStringList lst;
    for (const QString& s : strText.split(QRegularExpression(QStringLiteral("[,，、;；\\n]")), Qt::SkipEmptyParts)) {
        const QString strName = s.trimmed();
        if (!strName.isEmpty() && !lst.contains(strName)) lst << strName;
    }
    return lst;
}
}   // namespace

const QVector<abi::ParamSpec>& DlClassifyParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        dl::DlCommonParams::appendSpecs(v);   // 交付包、设备、检测区域、检测框、输入图
        abi::ParamSpec ok = spec("okClasses", "合格类别", T::Judge, "判定", P::Text, QString());
        ok.strTip = QStringLiteral("判成这些类别才算合格，几个类别用逗号或顿号隔开。**留空 = 包里的第一个类别**"
                                   "（姊妹项目的惯例：良品排在最前）。名字照交付包里的写");
        v.push_back(ok);
        abi::ParamSpec conf = spec("confidenceMin", "置信度下限", T::Judge, "判定", P::Double, 0.0);
        conf.varMin = 0.0; conf.varMax = 1.0; conf.nDecimals = 3;
        conf.strTip = QStringLiteral("模型对判出来的那一类有多大把握（0 ~ 1）。0 = 只看类别；"
                                     "要把「拿不准的合格」也挡下来就调高，比如 0.9");
        v.push_back(conf);
        return v;
    }();
    return s_vecSpecs;
}

bool DlClassifyParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet c = params;   // 校验会钳位与填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "DlClassify", pCorrections)) return false;
    m_common.read(c);
    m_strOkClasses = c.value(QStringLiteral("okClasses")).toString();
    m_lstOkClasses = splitClassNames(m_strOkClasses);
    m_dConfidenceMin = c.value(QStringLiteral("confidenceMin")).toDouble();
    return true;
}

void DlClassifyParams::toJson(QJsonObject& o) const {
    m_common.toJson(o);
    o.insert(QStringLiteral("okClasses"), m_strOkClasses);
    o.insert(QStringLiteral("confidenceMin"), m_dConfidenceMin);
}

void DlClassifyParams::fromJson(const QJsonObject& o) {
    QString strErr;
    fromSet(abi::ParamSet::fromJson(o), &strErr);   // 缺键填缺省、越界钳位，与界面改参同一条路
}

}   // namespace quartz::tools
