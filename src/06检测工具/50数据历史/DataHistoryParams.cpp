// 20261021 ZJH Q16a-P4（设计 R4）：数据历史的参数声明与读写
#include "DataHistoryParams.h"
#include "ToolHelpers.h"   // 20260914 ZJH validateParams / spec / dbl 的唯一出处

namespace quartz::tools {

const QVector<abi::ParamSpec>& DataHistoryParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier;
        using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec vf = spec("valueFrom", "统计哪个值", T::Field, "输入", P::Text, QString());
        vf.strTip = QStringLiteral("上游一个单值字段「节点.字段」，例如 卡尺.value；读不到（上游跳过 / 出错 / NaN）不算一个样本");
        v.push_back(vf);
        abi::ParamSpec bs = spec("bufferSize", "缓冲长度", T::Field, "统计", P::Int, 100);
        bs.varMin = 2;
        bs.varMax = 100000;
        bs.strTip = QStringLiteral("最多留最近几个样本（满了丢最旧）；改小时保留最新的");
        v.push_back(bs);
        abi::ParamSpec gmin = spec("goodMin", "良品下限", T::Field, "统计", P::Double, -1e9);
        gmin.varMin = -1e9;
        gmin.varMax = 1e9;
        gmin.nDecimals = 4;
        gmin.strTip = QStringLiteral("样本落在 [良品下限, 良品上限] 里算「好」，用来算良率");
        v.push_back(gmin);
        abi::ParamSpec gmax = spec("goodMax", "良品上限", T::Field, "统计", P::Double, 1e9);
        gmax.varMin = -1e9;
        gmax.varMax = 1e9;
        gmax.nDecimals = 4;
        v.push_back(gmax);
        // 20261021 ZJH Q16a 评审 B-I9 / A-A2：放现场档（专家档里现场找不到）；只在**变大**时清空——临时参数用完恢复成原值、会话覆盖清掉回落，都不误清
        abi::ParamSpec rr = spec("resetRequest", "清空历史（数字加 1 即清空）", T::Field, "统计", P::Int, 0);
        rr.varMin = 0;
        rr.varMax = 2147483647;
        rr.strTip = QStringLiteral("改成比以往都大的数就清空一次缓冲（每次加 1）；改小不清。可开放给 PLC：换批 / 调机后加 1");
        v.push_back(rr);
        abi::ParamSpec ms = spec("minSamples", "攒够几个才判", T::Judge, "判定", P::Int, 1);
        ms.varMin = 1;
        ms.varMax = 100000;
        ms.strTip = QStringLiteral("样本数不到这个数时不判（ok 为真），免得刚开机一两个样本就报警");
        v.push_back(ms);
        abi::ParamSpec mmin = spec("meanMin", "均值下限", T::Judge, "判定", P::Double, -1e9);
        mmin.varMin = -1e9;
        mmin.varMax = 1e9;
        mmin.nDecimals = 4;
        v.push_back(mmin);
        abi::ParamSpec mmax = spec("meanMax", "均值上限", T::Judge, "判定", P::Double, 1e9);
        mmax.varMin = -1e9;
        mmax.varMax = 1e9;
        mmax.nDecimals = 4;
        v.push_back(mmax);
        // 20261021 ZJH Q16a 评审 B-I1：键按「来源字段 + Max」起名（来源 stddev），判定页与运行画面的「改限」才找得到
        abi::ParamSpec sg = spec("stddevMax", "标准差上限", T::Judge, "判定", P::Double, 1e9);
        sg.varMin = -1e9;
        sg.varMax = 1e9;
        sg.nDecimals = 4;
        sg.strTip = QStringLiteral("样本标准差（n−1）超过它报警：工艺不稳；至少 2 个样本才判");
        v.push_back(sg);
        // 20261021 ZJH Q16a 评审 B-M6：良率是 0–1 的比值（填 95 当百分比就恒 NG）——量程收到 0–1，缺省 0 = 不判
        abi::ParamSpec gr = spec("goodRatioMin", "良率下限", T::Judge, "判定", P::Double, 0.0);
        gr.varMin = 0.0;
        gr.varMax = 1.0;
        gr.nDecimals = 4;
        gr.strTip = QStringLiteral("0–1 的比值（0.95 = 95%）；缓冲里「好」的样本占比低于它报警；0 = 不判");
        v.push_back(gr);
        return v;
    }();
    return s_vecSpecs;
}

bool DataHistoryParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet c = params;   // 20260903 ZJH 校验会钳制与填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "DataHistory", pCorrections)) return false;
    m_strValueFrom = c.value(QStringLiteral("valueFrom")).toString().trimmed();
    m_nBufferSize = c.value(QStringLiteral("bufferSize")).toInt();
    m_dGoodMin = c.value(QStringLiteral("goodMin")).toDouble();
    m_dGoodMax = c.value(QStringLiteral("goodMax")).toDouble();
    m_nResetRequest = c.value(QStringLiteral("resetRequest")).toInt();
    m_nMinSamples = c.value(QStringLiteral("minSamples")).toInt();
    m_dMeanMin = c.value(QStringLiteral("meanMin")).toDouble();
    m_dMeanMax = c.value(QStringLiteral("meanMax")).toDouble();
    m_dStddevMax = c.value(QStringLiteral("stddevMax")).toDouble();
    m_dGoodRatioMin = c.value(QStringLiteral("goodRatioMin")).toDouble();
    return true;
}

void DataHistoryParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("valueFrom"), m_strValueFrom);
    o.insert(QStringLiteral("bufferSize"), m_nBufferSize);
    o.insert(QStringLiteral("goodMin"), m_dGoodMin);
    o.insert(QStringLiteral("goodMax"), m_dGoodMax);
    o.insert(QStringLiteral("resetRequest"), m_nResetRequest);
    o.insert(QStringLiteral("minSamples"), m_nMinSamples);
    o.insert(QStringLiteral("meanMin"), m_dMeanMin);
    o.insert(QStringLiteral("meanMax"), m_dMeanMax);
    o.insert(QStringLiteral("stddevMax"), m_dStddevMax);
    o.insert(QStringLiteral("goodRatioMin"), m_dGoodRatioMin);
}

// 20261021 ZJH 读盘走同一条校验（缺键填缺省、越界钳到边）
void DataHistoryParams::fromJson(const QJsonObject& o) {
    QString strErr;
    fromSet(abi::ParamSet::fromJson(o), &strErr);
}

}
