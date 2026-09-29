// 20260913 ZJH M4-P5 Task15：PLC 读参数与字编解码
// 20260929 ZJH 规范审查 P2-a：字编解码已挪到 06检测工具/00公共/PlcWordCodec.h，本文件只剩参数
#include "PlcReadParams.h"
#include <cmath>   // std::isfinite（scale 校验）

namespace quartz::tools {

namespace {

// 20260913 ZJH 两个枚举的显示文案与存盘值。存盘值用英文短名，不用序号——
// 序号一旦中间插入新档位，老方案就会静默换成另一种格式
const QStringList  kFormatText  = {QStringLiteral("无符号 16 位"), QStringLiteral("有符号 16 位"),
                                   QStringLiteral("无符号 32 位"), QStringLiteral("有符号 32 位"),
                                   QStringLiteral("32 位浮点")};
const QVariantList kFormatValue = {QStringLiteral("u16"), QStringLiteral("s16"),
                                   QStringLiteral("u32"), QStringLiteral("s32"), QStringLiteral("f32")};
const QStringList  kOrderText   = {QStringLiteral("高位字在前"), QStringLiteral("低位字在前")};
const QVariantList kOrderValue  = {QStringLiteral("highFirst"), QStringLiteral("lowFirst")};

}   // namespace

// 20260929 ZJH 规范审查 P2-a：plcFormatFromText / plcOrderFromText / plcWordsPerValue / plcDecodeValue / plcEncodeValue
// 挪到 06检测工具/00公共/PlcWordCodec.h（「PLC 读」「PLC 写」共用，header-only），本文件只剩参数类

const QVector<abi::ParamSpec>& PlcReadParams::specs() {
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
            s.strKey = QStringLiteral("count");
            s.strLabel = QStringLiteral("读取个数");
            s.tier = abi::ParamTier::Field;
            s.strGroup = QStringLiteral("目标");
            s.type = abi::ParamType::Int;
            s.varDefault = 1;
            s.varMin = 1;
            s.varMax = 64;
            s.strTip = QStringLiteral("读多少个**值**；32 位格式一个值占两个寄存器");
            v.push_back(s);
        }
        {
            abi::ParamSpec s;
            s.strKey = QStringLiteral("format");
            s.strLabel = QStringLiteral("数据格式");
            s.tier = abi::ParamTier::Field;
            s.strGroup = QStringLiteral("解释");
            s.type = abi::ParamType::Enum;
            s.varDefault = QStringLiteral("u16");
            s.lstEnumText = kFormatText;
            s.lstEnumValue = kFormatValue;
            v.push_back(s);
        }
        {
            abi::ParamSpec s;
            s.strKey = QStringLiteral("wordOrder");
            s.strLabel = QStringLiteral("字序");
            s.tier = abi::ParamTier::Expert;
            s.strGroup = QStringLiteral("解释");
            s.type = abi::ParamType::Enum;
            s.varDefault = QStringLiteral("highFirst");
            s.lstEnumText = kOrderText;
            s.lstEnumValue = kOrderValue;
            s.strTip = QStringLiteral("仅 32 位格式有意义。弄反会读出天文数字，与 PLC 侧的设定对齐");
            v.push_back(s);
        }
        {
            abi::ParamSpec s;
            s.strKey = QStringLiteral("scale");
            s.strLabel = QStringLiteral("缩放（除）");
            s.tier = abi::ParamTier::Field;
            s.strGroup = QStringLiteral("解释");
            s.type = abi::ParamType::Double;
            s.varDefault = 1.0;
            s.varMin = 1e-6;
            s.varMax = 1e6;
            s.nDecimals = 6;
            s.strTip = QStringLiteral("读到的整数除以它得到工程值。PLC 侧存 1234 表示 12.34 时填 100");
            v.push_back(s);
        }
        return v;
    }();
    return vec;
}

bool PlcReadParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    Q_UNUSED(pErr);   // 20260913 ZJH 值已由宿主按 specs 校验修正过，这里只取，不再报错（abi v2 契约）
    m_strChannel = params.value(QStringLiteral("channel")).toString().trimmed();
    m_nAddress   = params.value(QStringLiteral("address"), 0).toInt();
    m_nCount     = params.value(QStringLiteral("count"), 1).toInt();
    m_format     = plcFormatFromText(params.value(QStringLiteral("format"), QStringLiteral("u16")).toString());
    m_order      = plcOrderFromText(params.value(QStringLiteral("wordOrder"), QStringLiteral("highFirst")).toString());
    m_dScale     = params.value(QStringLiteral("scale"), 1.0).toDouble();
    // 20260913 ZJH 防御性再校验：缩放为 0 会让每个读数变成无穷大。宿主的 varMin 已经挡住了，
    // 但 load() 走的是 JSON 直读、不过 validate，那条路必须自己兜住
    if (!(m_dScale > 0.0) || !std::isfinite(m_dScale)) m_dScale = 1.0;
    if (m_nCount < 1) m_nCount = 1;
    return true;
}

void PlcReadParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("channel"), m_strChannel);
    o.insert(QStringLiteral("address"), m_nAddress);
    o.insert(QStringLiteral("count"), m_nCount);
    o.insert(QStringLiteral("format"), kFormatValue[static_cast<int>(m_format)].toString());
    o.insert(QStringLiteral("wordOrder"), kOrderValue[static_cast<int>(m_order)].toString());
    o.insert(QStringLiteral("scale"), m_dScale);
}

void PlcReadParams::fromJson(const QJsonObject& o) {
    m_strChannel = o.value(QStringLiteral("channel")).toString().trimmed();
    m_nAddress   = o.value(QStringLiteral("address")).toInt(0);
    m_nCount     = o.value(QStringLiteral("count")).toInt(1);
    m_format     = plcFormatFromText(o.value(QStringLiteral("format")).toString(QStringLiteral("u16")));
    m_order      = plcOrderFromText(o.value(QStringLiteral("wordOrder")).toString(QStringLiteral("highFirst")));
    m_dScale     = o.value(QStringLiteral("scale")).toDouble(1.0);
    if (!(m_dScale > 0.0) || !std::isfinite(m_dScale)) m_dScale = 1.0;
    if (m_nCount < 1) m_nCount = 1;
}

}   // namespace quartz::tools
