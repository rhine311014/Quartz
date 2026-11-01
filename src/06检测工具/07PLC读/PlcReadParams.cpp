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
// 20261031 ZJH 数据格式五档的存盘值，与上面的显示文字逐项对应
const QVariantList kFormatValue = {QStringLiteral("u16"), QStringLiteral("s16"),
                                   QStringLiteral("u32"), QStringLiteral("s32"), QStringLiteral("f32")};
const QStringList  kOrderText   = {QStringLiteral("高位字在前"), QStringLiteral("低位字在前")};  // 20261031 ZJH 字序两档的显示文字
const QVariantList kOrderValue  = {QStringLiteral("highFirst"), QStringLiteral("lowFirst")};  // 20261031 ZJH 字序两档的存盘值

}   // namespace

// 20260929 ZJH 规范审查 P2-a：plcFormatFromText / plcOrderFromText / plcWordsPerValue / plcDecodeValue / plcEncodeValue
// 挪到 06检测工具/00公共/PlcWordCodec.h（「PLC 读」「PLC 写」共用，header-only），本文件只剩参数类

// 20261031 ZJH PLC 读的参数规格表：通道、地址、个数、格式、字序、缩放六项。首次调用时建好，之后一直复用
const QVector<abi::ParamSpec>& PlcReadParams::specs() {
    // 20261031 ZJH 函数内静态量加立即调用的 lambda：整个进程只建一次，C++11 起初始化线程安全
    static const QVector<abi::ParamSpec> vec = [] {
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 按属性表的显示顺序逐条追加
        {
            abi::ParamSpec s;       // 20261031 ZJH 通道：逐项手填规格
            s.strKey = QStringLiteral("channel");  // 20261031 ZJH 键名：配方 JSON 与参数集按它存取
            s.strLabel = QStringLiteral("通道");     // 20261031 ZJH 属性表上显示的名字
            s.tier = abi::ParamTier::Field;        // 20261031 ZJH 现场层
            s.strGroup = QStringLiteral("目标");     // 20261031 ZJH 归在「目标」分组
            s.type = abi::ParamType::Text;         // 20261031 ZJH 文本输入
            s.varDefault = QString();              // 20261031 ZJH 缺省空，必须填
            // 20261101 ZJH P2-1（用户 11-01 现场走查：通道要手打、没有通道时不知道去哪里配）：悬停说清在工具面板下拉里选、没有怎么建
            s.strTip = QStringLiteral("从哪个 PLC 读：在工具面板的下拉里选方案里的 PLC 通道，没有就选「新建 PLC 通道…」");
            v.push_back(s);                        // 20261031 ZJH 入表
        }
        {
            abi::ParamSpec s;                      // 20261031 ZJH 起始地址
            s.strKey = QStringLiteral("address");  // 20261031 ZJH 键名
            s.strLabel = QStringLiteral("起始地址");   // 20261031 ZJH 显示名
            s.tier = abi::ParamTier::Field;        // 20261031 ZJH 现场层
            s.strGroup = QStringLiteral("目标");     // 20261031 ZJH 分组「目标」
            s.type = abi::ParamType::Int;          // 20261031 ZJH 整数类型
            s.varDefault = 0;                      // 20261031 ZJH 缺省 0
            s.varMin = 0;  // 20261031 ZJH 最小 0
            s.varMax = 65535;                      // 20261031 ZJH 最大 65535（16 位地址空间）
            v.push_back(s);                        // 20261031 ZJH 入表
        }
        {
            abi::ParamSpec s;                      // 20261031 ZJH 读取个数
            s.strKey = QStringLiteral("count");    // 20261031 ZJH 键名
            s.strLabel = QStringLiteral("读取个数");   // 20261031 ZJH 显示名
            s.tier = abi::ParamTier::Field;        // 20261031 ZJH 现场层
            s.strGroup = QStringLiteral("目标");     // 20261031 ZJH 分组「目标」
            s.type = abi::ParamType::Int;          // 20261031 ZJH 整数类型
            s.varDefault = 1;                      // 20261031 ZJH 缺省 1
            s.varMin = 1;  // 20261031 ZJH 最少 1 个
            s.varMax = 64;  // 20261031 ZJH 最多 64 个
            s.strTip = QStringLiteral("读多少个**值**；32 位格式一个值占两个寄存器");  // 20261031 ZJH 悬停提示：数的是值，不是寄存器
            v.push_back(s);  // 20261031 ZJH 入表
        }
        {
            abi::ParamSpec s;  // 20261031 ZJH 数据格式
            s.strKey = QStringLiteral("format");  // 20261031 ZJH 键名
            s.strLabel = QStringLiteral("数据格式");  // 20261031 ZJH 显示名
            s.tier = abi::ParamTier::Field;       // 20261031 ZJH 现场层
            s.strGroup = QStringLiteral("解释");    // 20261031 ZJH 分组「解释」
            s.type = abi::ParamType::Enum;        // 20261031 ZJH 枚举类型
            s.varDefault = QStringLiteral("u16");  // 20261031 ZJH 缺省无符号 16 位
            s.lstEnumText = kFormatText;           // 20261031 ZJH 五档显示文字
            s.lstEnumValue = kFormatValue;         // 20261031 ZJH 五档存盘值
            v.push_back(s);                        // 20261031 ZJH 入表
        }
        {
            abi::ParamSpec s;                      // 20261031 ZJH 字序
            s.strKey = QStringLiteral("wordOrder");  // 20261031 ZJH 键名
            s.strLabel = QStringLiteral("字序");       // 20261031 ZJH 显示名
            s.tier = abi::ParamTier::Expert;         // 20261031 ZJH 专家层
            s.strGroup = QStringLiteral("解释");       // 20261031 ZJH 分组「解释」
            s.type = abi::ParamType::Enum;           // 20261031 ZJH 枚举类型
            s.varDefault = QStringLiteral("highFirst");  // 20261031 ZJH 缺省高位字在前
            s.lstEnumText = kOrderText;                  // 20261031 ZJH 两档显示文字
            s.lstEnumValue = kOrderValue;                // 20261031 ZJH 两档存盘值
            // 20261031 ZJH 悬停提示：只对 32 位格式有意义
            s.strTip = QStringLiteral("仅 32 位格式有意义。弄反会读出天文数字，与 PLC 侧的设定对齐");
            v.push_back(s);  // 20261031 ZJH 入表
        }
        {
            abi::ParamSpec s;  // 20261031 ZJH 缩放（除数）
            s.strKey = QStringLiteral("scale");  // 20261031 ZJH 键名
            s.strLabel = QStringLiteral("缩放（除）");  // 20261031 ZJH 显示名
            s.tier = abi::ParamTier::Field;        // 20261031 ZJH 现场层
            s.strGroup = QStringLiteral("解释");     // 20261031 ZJH 分组「解释」
            s.type = abi::ParamType::Double;       // 20261031 ZJH 浮点类型
            s.varDefault = 1.0;                    // 20261031 ZJH 缺省 1，不缩放
            s.varMin = 1e-6;                       // 20261031 ZJH 下限取正数，挡住除零
            s.varMax = 1e6;                        // 20261031 ZJH 上限
            s.nDecimals = 6;                       // 20261031 ZJH 六位小数
            // 20261031 ZJH 悬停提示：举例说明怎么填
            s.strTip = QStringLiteral("读到的整数除以它得到工程值。PLC 侧存 1234 表示 12.34 时填 100");
            v.push_back(s);                        // 20261031 ZJH 入表
        }
        return v;  // 20261031 ZJH 交出建好的规格表
    }();
    return vec;    // 20261031 ZJH 返回全进程共享的那一份
}

// 20261031 ZJH 取参数写进成员：值已由宿主按规格钳好，这里只取不校验，恒返回真
bool PlcReadParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    Q_UNUSED(pErr);   // 20260913 ZJH 值已由宿主按 specs 校验修正过，这里只取，不再报错（abi v2 契约）
    m_strChannel = params.value(QStringLiteral("channel")).toString().trimmed();  // 20261031 ZJH 通道名，去首尾空白
    m_nAddress   = params.value(QStringLiteral("address"), 0).toInt();            // 20261031 ZJH 起始地址，缺省 0
    m_nCount     = params.value(QStringLiteral("count"), 1).toInt();              // 20261031 ZJH 读取个数，缺省 1
    // 20261031 ZJH 数据格式，认不出按无符号 16 位
    m_format     = plcFormatFromText(params.value(QStringLiteral("format"), QStringLiteral("u16")).toString());
    // 20261031 ZJH 字序，认不出按高位字在前
    m_order      = plcOrderFromText(params.value(QStringLiteral("wordOrder"), QStringLiteral("highFirst")).toString());
    m_dScale     = params.value(QStringLiteral("scale"), 1.0).toDouble();         // 20261031 ZJH 缩放，缺省 1
    // 20260913 ZJH 防御性再校验：缩放为 0 会让每个读数变成无穷大。宿主的 varMin 已经挡住了，
    // 但 load() 走的是 JSON 直读、不过 validate，那条路必须自己兜住
    if (!(m_dScale > 0.0) || !std::isfinite(m_dScale)) m_dScale = 1.0;
    if (m_nCount < 1) m_nCount = 1;  // 20261031 ZJH 个数至少 1
    return true;                     // 20261031 ZJH 接受
}

// 20261031 ZJH 把成员按键名写进 JSON 存配方，两个枚举存英文短名
void PlcReadParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("channel"), m_strChannel);  // 20261031 ZJH 通道名
    o.insert(QStringLiteral("address"), m_nAddress);    // 20261031 ZJH 起始地址
    o.insert(QStringLiteral("count"), m_nCount);        // 20261031 ZJH 读取个数
    // 20261031 ZJH 数据格式按枚举序号查存盘值
    o.insert(QStringLiteral("format"), kFormatValue[static_cast<int>(m_format)].toString());
    // 20261031 ZJH 字序按枚举序号查存盘值
    o.insert(QStringLiteral("wordOrder"), kOrderValue[static_cast<int>(m_order)].toString());
    o.insert(QStringLiteral("scale"), m_dScale);        // 20261031 ZJH 缩放
}

// 20261031 ZJH 从配方 JSON 直接读回（不经宿主校验），缺键取缺省，缩放与个数自己兜底
void PlcReadParams::fromJson(const QJsonObject& o) {
    m_strChannel = o.value(QStringLiteral("channel")).toString().trimmed();  // 20261031 ZJH 通道名，去首尾空白
    m_nAddress   = o.value(QStringLiteral("address")).toInt(0);              // 20261031 ZJH 起始地址，缺省 0
    m_nCount     = o.value(QStringLiteral("count")).toInt(1);                // 20261031 ZJH 读取个数，缺省 1
    // 20261031 ZJH 数据格式，缺键或认不出按无符号 16 位
    m_format     = plcFormatFromText(o.value(QStringLiteral("format")).toString(QStringLiteral("u16")));
    // 20261031 ZJH 字序，缺键或认不出按高位字在前
    m_order      = plcOrderFromText(o.value(QStringLiteral("wordOrder")).toString(QStringLiteral("highFirst")));
    m_dScale     = o.value(QStringLiteral("scale")).toDouble(1.0);           // 20261031 ZJH 缩放，缺省 1
    if (!(m_dScale > 0.0) || !std::isfinite(m_dScale)) m_dScale = 1.0;       // 20261031 ZJH 缩放不是正的有限数就回落 1，免得读数成无穷大
    if (m_nCount < 1) m_nCount = 1;  // 20261031 ZJH 个数至少 1
}

}   // namespace quartz::tools
