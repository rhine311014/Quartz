// 20260913 ZJH M4-P5 Task15：PLC 读参数与字编解码
#include "PlcReadParams.h"
#include <cmath>
#include <cstring>
#include <limits>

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

PlcWordFormat plcFormatFromText(const QString& s) {
    if (s == QLatin1String("s16")) return PlcWordFormat::S16;
    if (s == QLatin1String("u32")) return PlcWordFormat::U32;
    if (s == QLatin1String("s32")) return PlcWordFormat::S32;
    if (s == QLatin1String("f32")) return PlcWordFormat::F32;
    return PlcWordFormat::U16;   // 20260913 ZJH 认不出按最保守的档：单字无符号，不会越界读
}

PlcWordOrder plcOrderFromText(const QString& s) {
    return s == QLatin1String("lowFirst") ? PlcWordOrder::LowFirst : PlcWordOrder::HighFirst;
}

int plcWordsPerValue(PlcWordFormat fmt) {
    return (fmt == PlcWordFormat::U16 || fmt == PlcWordFormat::S16) ? 1 : 2;
}

double plcDecodeValue(const QVector<quint16>& words, int nAt, PlcWordFormat fmt, PlcWordOrder order) {
    if (nAt < 0 || nAt >= words.size()) return 0.0;
    if (fmt == PlcWordFormat::U16) return static_cast<double>(words[nAt]);
    if (fmt == PlcWordFormat::S16) return static_cast<double>(static_cast<qint16>(words[nAt]));
    if (nAt + 1 >= words.size()) return 0.0;

    // 20260913 ZJH highFirst = 高位字在低地址。拼成 32 位之后再按目标类型解释
    const quint16 nHi = (order == PlcWordOrder::HighFirst) ? words[nAt] : words[nAt + 1];
    const quint16 nLo = (order == PlcWordOrder::HighFirst) ? words[nAt + 1] : words[nAt];
    const quint32 nRaw = (static_cast<quint32>(nHi) << 16) | static_cast<quint32>(nLo);

    if (fmt == PlcWordFormat::U32) return static_cast<double>(nRaw);
    if (fmt == PlcWordFormat::S32) return static_cast<double>(static_cast<qint32>(nRaw));
    // 20260913 ZJH f32：**位模式重解释**，不是整数转浮点。用 memcpy 而不是指针强转——
    // 后者是严格别名违例，MSVC 现在不报但优化级别一变就可能出错
    float f = 0.0f;
    std::memcpy(&f, &nRaw, sizeof(f));
    return static_cast<double>(f);
}

bool plcEncodeValue(double dValue, PlcWordFormat fmt, PlcWordOrder order, QVector<quint16>* pOut) {
    if (!pOut) return false;
    // 20260913 ZJH 非有限值（上游算子失败时可能给出 NaN）一律拒绝：写进 PLC 会变成一个
    // 看着正常的整数，比报错危险得多
    if (!std::isfinite(dValue)) return false;

    // 20260929 ZJH 规范审查 P1-1：四档整数格式一律「先 std::round 取整、再按 double 判范围、最后才转整数」。
    // 原来用 std::llround 取整——它超出 long long 范围时结果未定义，MSVC 实测一律返回 0（1e19 / -1e19 / 3e38 都是 0），
    // 0 落在每一档量程之内，于是一个有限的超大值被当成 0 写进 PLC，正是上面那条注释说要防的「看着正常的整数」。
    // std::round 的舍入规则与 llround 相同（半数远离零），结果仍是 double、超大值原样保留，范围检查因此对任何有限输入都成立
    switch (fmt) {
        case PlcWordFormat::U16: {
            const double d = std::round(dValue);   // 取整后仍是 double，量程外的值原样保留给下一行判
            if (d < 0.0 || d > 65535.0) return false;   // 超出无符号 16 位量程：拒绝，调用方报「超出目标格式量程」
            pOut->append(static_cast<quint16>(d));
            return true;
        }
        case PlcWordFormat::S16: {
            const double d = std::round(dValue);   // 同上：先取整再判范围
            if (d < -32768.0 || d > 32767.0) return false;
            pOut->append(static_cast<quint16>(static_cast<qint16>(d)));
            return true;
        }
        case PlcWordFormat::U32:
        case PlcWordFormat::S32:
        case PlcWordFormat::F32: {
            quint32 nRaw = 0;
            if (fmt == PlcWordFormat::F32) {
                // 20260929 ZJH 规范审查 P1-1：超出 float 范围的 double 转 float 是未定义行为（MSVC 给 ±inf），
                // 写进 PLC 就是一个无穷大；与整数档同一口径，按超量程拒绝
                if (std::fabs(dValue) > static_cast<double>(std::numeric_limits<float>::max())) return false;
                const float f = static_cast<float>(dValue);
                std::memcpy(&nRaw, &f, sizeof(nRaw));
            } else if (fmt == PlcWordFormat::U32) {
                const double d = std::round(dValue);   // 先取整再判范围（理由见 switch 前那段）
                if (d < 0.0 || d > 4294967295.0) return false;
                nRaw = static_cast<quint32>(d);
            } else {
                const double d = std::round(dValue);   // 先取整再判范围（理由见 switch 前那段）
                if (d < -2147483648.0 || d > 2147483647.0) return false;
                nRaw = static_cast<quint32>(static_cast<qint32>(d));
            }
            const quint16 nHi = static_cast<quint16>((nRaw >> 16) & 0xFFFF);
            const quint16 nLo = static_cast<quint16>(nRaw & 0xFFFF);
            if (order == PlcWordOrder::HighFirst) { pOut->append(nHi); pOut->append(nLo); }
            else                                  { pOut->append(nLo); pOut->append(nHi); }
            return true;
        }
    }
    return false;
}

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
