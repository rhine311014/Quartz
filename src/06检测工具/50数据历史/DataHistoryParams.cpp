// 20261021 ZJH Q16a-P4（设计 R4）：数据历史的参数声明与读写
#include "DataHistoryParams.h"
#include "ToolHelpers.h"   // 20260914 ZJH validateParams / spec / dbl 的唯一出处

namespace quartz::tools {

// 20261031 ZJH 数据历史的参数规格：输入、统计、判定三组
const QVector<abi::ParamSpec>& DataHistoryParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时建一次，之后共用
        using T = abi::ParamTier;  // 20261031 ZJH 层级简写
        using P = abi::ParamType;  // 20261031 ZJH 类型简写
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 逐个追加的规格
        abi::ParamSpec vf = spec("valueFrom", "统计哪个值", T::Field, "输入", P::Text, QString());  // 20261031 ZJH 统计哪个值：现场档文本，缺省空
        // 20261031 ZJH 提示：写成「节点.字段」，读不到不算样本
        vf.strTip = QStringLiteral("上游一个单值字段「节点.字段」，例如 卡尺.value；读不到（上游跳过 / 出错 / NaN）不算一个样本");
        v.push_back(vf);            // 20261031 ZJH 统计哪个值入表
        abi::ParamSpec bs = spec("bufferSize", "缓冲长度", T::Field, "统计", P::Int, 100);         // 20261031 ZJH 缓冲长度：现场档，缺省 100
        bs.varMin = 2;              // 20261031 ZJH 至少 2 个
        bs.varMax = 100000;         // 20261031 ZJH 至多 100000 个
        bs.strTip = QStringLiteral("最多留最近几个样本（满了丢最旧）；改小时保留最新的");  // 20261031 ZJH 提示：满了丢最旧，改小保留最新
        v.push_back(bs);            // 20261031 ZJH 缓冲长度入表
        abi::ParamSpec gmin = spec("goodMin", "良品下限", T::Field, "统计", P::Double, -1e9);  // 20261031 ZJH 良品下限：缺省不限
        gmin.varMin = -1e9;         // 20261031 ZJH 哨兵下界
        gmin.varMax = 1e9;          // 20261031 ZJH 哨兵上界
        gmin.nDecimals = 4;         // 20261031 ZJH 四位小数
        gmin.strTip = QStringLiteral("样本落在 [良品下限, 良品上限] 里算「好」，用来算良率");  // 20261031 ZJH 提示：落在良品区间里算好，用来算良率
        v.push_back(gmin);          // 20261031 ZJH 良品下限入表
        abi::ParamSpec gmax = spec("goodMax", "良品上限", T::Field, "统计", P::Double, 1e9);  // 20261031 ZJH 良品上限：缺省不限
        gmax.varMin = -1e9;         // 20261031 ZJH 哨兵下界
        gmax.varMax = 1e9;          // 20261031 ZJH 哨兵上界
        gmax.nDecimals = 4;         // 20261031 ZJH 四位小数
        v.push_back(gmax);          // 20261031 ZJH 良品上限入表
        // 20261021 ZJH Q16a 评审 B-I9 / A-A2：放现场档（专家档里现场找不到）；只在**变大**时清空——临时参数用完恢复成原值、会话覆盖清掉回落，都不误清
        abi::ParamSpec rr = spec("resetRequest", "清空历史（数字加 1 即清空）", T::Field, "统计", P::Int, 0);
        rr.varMin = 0;              // 20261031 ZJH 从 0 起
        rr.varMax = 2147483647;     // 20261031 ZJH 上限取 int 最大值
        // 20261031 ZJH 提示：改成更大的数清空一次，改小不清
        rr.strTip = QStringLiteral("改成比以往都大的数就清空一次缓冲（每次加 1）；改小不清。可开放给 PLC：换批 / 调机后加 1");
        v.push_back(rr);            // 20261031 ZJH 清空计数入表
        abi::ParamSpec ms = spec("minSamples", "攒够几个才判", T::Judge, "判定", P::Int, 1);  // 20261031 ZJH 攒够几个才判：判定档，缺省 1
        ms.varMin = 1;              // 20261031 ZJH 至少 1 个
        ms.varMax = 100000;         // 20261031 ZJH 至多 100000 个
        // 20261031 ZJH 提示：样本不够时不判
        ms.strTip = QStringLiteral("样本数不到这个数时不判（ok 为真），免得刚开机一两个样本就报警");
        v.push_back(ms);            // 20261031 ZJH 攒够几个才判入表
        abi::ParamSpec mmin = spec("meanMin", "均值下限", T::Judge, "判定", P::Double, -1e9);  // 20261031 ZJH 均值下限：判定档，缺省不判
        mmin.varMin = -1e9;         // 20261031 ZJH 哨兵下界
        mmin.varMax = 1e9;          // 20261031 ZJH 哨兵上界
        mmin.nDecimals = 4;         // 20261031 ZJH 四位小数
        v.push_back(mmin);          // 20261031 ZJH 均值下限入表
        abi::ParamSpec mmax = spec("meanMax", "均值上限", T::Judge, "判定", P::Double, 1e9);  // 20261031 ZJH 均值上限：判定档，缺省不判
        mmax.varMin = -1e9;         // 20261031 ZJH 哨兵下界
        mmax.varMax = 1e9;          // 20261031 ZJH 哨兵上界
        mmax.nDecimals = 4;         // 20261031 ZJH 四位小数
        v.push_back(mmax);          // 20261031 ZJH 均值上限入表
        // 20261021 ZJH Q16a 评审 B-I1：键按「来源字段 + Max」起名（来源 stddev），判定页与运行画面的「改限」才找得到
        abi::ParamSpec sg = spec("stddevMax", "标准差上限", T::Judge, "判定", P::Double, 1e9);
        sg.varMin = -1e9;           // 20261031 ZJH 哨兵下界
        sg.varMax = 1e9;            // 20261031 ZJH 哨兵上界
        sg.nDecimals = 4;           // 20261031 ZJH 四位小数
        sg.strTip = QStringLiteral("样本标准差（n−1）超过它报警：工艺不稳；至少 2 个样本才判");  // 20261031 ZJH 提示：样本标准差超过它报警，至少 2 个样本才判
        v.push_back(sg);            // 20261031 ZJH 标准差上限入表
        // 20261021 ZJH Q16a 评审 B-M6：良率是 0–1 的比值（填 95 当百分比就恒 NG）——量程收到 0–1，缺省 0 = 不判
        abi::ParamSpec gr = spec("goodRatioMin", "良率下限", T::Judge, "判定", P::Double, 0.0);
        gr.varMin = 0.0;            // 20261031 ZJH 从 0 起
        gr.varMax = 1.0;            // 20261031 ZJH 到 1 为止（比值，不是百分数）
        gr.nDecimals = 4;           // 20261031 ZJH 四位小数
        gr.strTip = QStringLiteral("0–1 的比值（0.95 = 95%）；缓冲里「好」的样本占比低于它报警；0 = 不判");  // 20261031 ZJH 提示：比值口径，0 不判
        v.push_back(gr);            // 20261031 ZJH 良率下限入表
        return v;                   // 20261031 ZJH 交给静态变量保存
    }();
    return s_vecSpecs;              // 20261031 ZJH 返回全进程共用的规格表
}

// 20261031 ZJH 校验参数集并装进成员。pCorrections 收钳位记录，校验不过返回假
bool DataHistoryParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet c = params;   // 20260903 ZJH 校验会钳制与填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "DataHistory", pCorrections)) return false;  // 20261031 ZJH 校验不过就不动成员（本节点没有枚举键，单键越界只钳位）
    m_strValueFrom = c.value(QStringLiteral("valueFrom")).toString().trimmed();        // 20261031 ZJH 上游字段去首尾空白
    m_nBufferSize = c.value(QStringLiteral("bufferSize")).toInt();                     // 20261031 ZJH 缓冲长度
    m_dGoodMin = c.value(QStringLiteral("goodMin")).toDouble();                        // 20261031 ZJH 良品下限
    m_dGoodMax = c.value(QStringLiteral("goodMax")).toDouble();                        // 20261031 ZJH 良品上限
    m_nResetRequest = c.value(QStringLiteral("resetRequest")).toInt();                 // 20261031 ZJH 清空计数
    m_nMinSamples = c.value(QStringLiteral("minSamples")).toInt();                     // 20261031 ZJH 攒够几个才判
    m_dMeanMin = c.value(QStringLiteral("meanMin")).toDouble();                        // 20261031 ZJH 均值下限
    m_dMeanMax = c.value(QStringLiteral("meanMax")).toDouble();                        // 20261031 ZJH 均值上限
    m_dStddevMax = c.value(QStringLiteral("stddevMax")).toDouble();                    // 20261031 ZJH 标准差上限
    m_dGoodRatioMin = c.value(QStringLiteral("goodRatioMin")).toDouble();              // 20261031 ZJH 良率下限
    return true;  // 20261031 ZJH 装载成功
}

// 20261031 ZJH 参数写成 JSON，键与规格表一致
void DataHistoryParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("valueFrom"), m_strValueFrom);  // 20261031 ZJH 统计哪个值
    o.insert(QStringLiteral("bufferSize"), m_nBufferSize);  // 20261031 ZJH 缓冲长度
    o.insert(QStringLiteral("goodMin"), m_dGoodMin);        // 20261031 ZJH 良品下限
    o.insert(QStringLiteral("goodMax"), m_dGoodMax);        // 20261031 ZJH 良品上限
    o.insert(QStringLiteral("resetRequest"), m_nResetRequest);  // 20261031 ZJH 清空计数
    o.insert(QStringLiteral("minSamples"), m_nMinSamples);      // 20261031 ZJH 攒够几个才判
    o.insert(QStringLiteral("meanMin"), m_dMeanMin);            // 20261031 ZJH 均值下限
    o.insert(QStringLiteral("meanMax"), m_dMeanMax);            // 20261031 ZJH 均值上限
    o.insert(QStringLiteral("stddevMax"), m_dStddevMax);        // 20261031 ZJH 标准差上限
    o.insert(QStringLiteral("goodRatioMin"), m_dGoodRatioMin);  // 20261031 ZJH 良率下限
}

// 20261021 ZJH 读盘走同一条校验（缺键填缺省、越界钳到边）
void DataHistoryParams::fromJson(const QJsonObject& o) {
    QString strErr;  // 20261031 ZJH 收校验原因，读盘这里不往外报
    fromSet(abi::ParamSet::fromJson(o), &strErr);  // 20261031 ZJH 缺键填缺省、越界钳位
}

}
