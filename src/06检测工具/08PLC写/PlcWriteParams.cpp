// 20260913 ZJH M4-P5 Task16：PLC 写参数实现
#include "PlcWriteParams.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {

namespace {
const QStringList  kMissText  = {QStringLiteral("整条失败"), QStringLiteral("补零继续")};  // 20261031 ZJH 缺字段策略两档的显示文字
const QVariantList kMissValue = {QStringLiteral("fail"), QStringLiteral("zero")};  // 20261031 ZJH 两档的存盘值，与显示文字逐项对应
}   // namespace

// 20261031 ZJH 解析输出分配表的 JSON 文本，逐行核 key / format / wordOrder / scale。全部合格返回真并填好 pOut，任一行不合格返回假、原因点名第几行
bool PlcWriteParams::parseRows(const QString& strJson, QVector<PlcWriteRow>* pOut, QString* pErr) {
    if (!pOut) return false;  // 20261031 ZJH 没给输出容器：直接失败
    pOut->clear();            // 20261031 ZJH 先清空输出

    const QString s = strJson.trimmed();  // 20261031 ZJH 去掉首尾空白的原文
    if (s.isEmpty()) return true;   // 20260913 ZJH 空文本等同空表，写零个字，不算错

    QJsonParseError err{};          // 20261031 ZJH JSON 解析的出错信息
    const QJsonDocument doc = QJsonDocument::fromJson(s.toUtf8(), &err);  // 20261031 ZJH 按 UTF-8 解析整段文本
    // 20261031 ZJH 不是合法 JSON：报偏移量与原因
    if (err.error != QJsonParseError::NoError) {
        // 20260913 ZJH 文案带**偏移量**：rows 是用户手敲的 JSON，只说「格式错」找不到是哪个字符
        if (pErr) {
            // 20261031 ZJH 原因带字符偏移，方便找到敲错的位置
            *pErr = QCoreApplication::translate("PlcWriteParams", "映射表不是合法 JSON（第 %1 个字符附近）：%2")
                        .arg(err.offset).arg(err.errorString());
        }
        return false;  // 20261031 ZJH 拒绝
    }
    // 20261031 ZJH 顶层不是数组：拒绝
    if (!doc.isArray()) {
        // 20261031 ZJH 原因附上正确写法的样子
        if (pErr) *pErr = QCoreApplication::translate("PlcWriteParams", "映射表必须是数组，形如 [{\"key\":\"节点.字段\",...}]");
        return false;  // 20261031 ZJH 拒绝
    }

    const QJsonArray arr = doc.array();  // 20261031 ZJH 映射行数组
    // 20261031 ZJH 逐行解析
    for (int i = 0; i < arr.size(); ++i) {
        // 20261031 ZJH 这一行不是 JSON 对象：拒绝并点名行号
        if (!arr[i].isObject()) {
            // 20261031 ZJH 原因点名第几行（从 1 起）
            if (pErr) *pErr = QCoreApplication::translate("PlcWriteParams", "映射表第 %1 行不是对象").arg(i + 1);
            return false;  // 20261031 ZJH 拒绝
        }
        const QJsonObject o = arr[i].toObject();  // 20261031 ZJH 这一行的对象
        PlcWriteRow row;   // 20261031 ZJH 解析出的一行
        row.strKey = o.value(QStringLiteral("key")).toString().trimmed();  // 20261031 ZJH 结果表键，去首尾空白
        // 20261031 ZJH 没写 key：拒绝并点名行号
        if (row.strKey.isEmpty()) {
            // 20261031 ZJH 原因点名第几行缺 key
            if (pErr) *pErr = QCoreApplication::translate("PlcWriteParams", "映射表第 %1 行缺少 key").arg(i + 1);
            return false;  // 20261031 ZJH 拒绝
        }
        // 20261029 ZJH 审核 S7：缺键才取缺省（u16 / highFirst）；有键但不认识（大小写、别名、不是字符串）整表拒绝并点名。
        // 原来认不出就静默回落成 u16——32 位的一行只占 1 个字，这一行之后每一行整体前移一个寄存器写进 PLC，而状态还是 Ok
        const QJsonValue valFormat = o.value(QStringLiteral("format"));   // 20261029 ZJH 这一行写的 format（可能缺）
        // 20261029 ZJH 有这个键：原文必须在白名单里（非字符串的值按它的文字形式点名）
        if (!valFormat.isUndefined()) {
            const QString strFormat = valFormat.isString() ? valFormat.toString() : valFormat.toVariant().toString();   // 20261029 ZJH 原文
            // 20261029 ZJH 不是字符串或不认识：拒绝，文案点名第几行、写的是什么、只认哪几个
            if (!valFormat.isString() || !plcFormatKnown(strFormat)) {
                // 20261031 ZJH 原因点名行号、原文与可选取值
                if (pErr) *pErr = QCoreApplication::translate("PlcWriteParams", "映射表第 %1 行的 format「%2」不认识，只认 u16 / s16 / u32 / s32 / f32（区分大小写）").arg(i + 1).arg(strFormat);
                return false;   // 20261029 ZJH 配置错：一个字都不写
            }
        }
        row.format = plcFormatFromText(valFormat.toString(QStringLiteral("u16")));   // 20261029 ZJH 走到这里：缺键取 u16，有键必认识
        const QJsonValue valOrder = o.value(QStringLiteral("wordOrder"));   // 20261029 ZJH 这一行写的字序（可能缺）
        // 20261029 ZJH 有这个键：原文必须在白名单里
        if (!valOrder.isUndefined()) {
            const QString strOrder = valOrder.isString() ? valOrder.toString() : valOrder.toVariant().toString();   // 20261029 ZJH 原文
            // 20261029 ZJH 不是字符串或不认识：拒绝并点名
            if (!valOrder.isString() || !plcOrderKnown(strOrder)) {
                // 20261031 ZJH 原因点名行号、原文与可选取值
                if (pErr) *pErr = QCoreApplication::translate("PlcWriteParams", "映射表第 %1 行的 wordOrder「%2」不认识，只认 highFirst / lowFirst（区分大小写）").arg(i + 1).arg(strOrder);
                return false;   // 20261029 ZJH 配置错：一个字都不写
            }
        }
        row.order  = plcOrderFromText(valOrder.toString(QStringLiteral("highFirst")));   // 20261029 ZJH 缺键取 highFirst，有键必认识
        row.dScale = o.value(QStringLiteral("scale")).toDouble(1.0);                     // 20261031 ZJH 乘数，缺键或不是数按 1
        // 20261029 ZJH 全仓审核相邻问题：判定改走 abi::plcScaleUsable（编辑期体检同一份）
        if (!abi::plcScaleUsable(row.dScale)) {
            // 20260913 ZJH 乘数为 0 会把每个读数都压成 0 写进 PLC——那是「看着成功的错」，必须拦
            if (pErr) *pErr = QCoreApplication::translate("PlcWriteParams", "映射表第 %1 行的 scale 为 %2，必须是非零有限值").arg(i + 1).arg(row.dScale);
            return false;  // 20261031 ZJH 拒绝
        }
        pOut->append(row);  // 20261031 ZJH 这一行合格，收下
    }
    return true;            // 20261031 ZJH 全部行合格
}

// 20261031 ZJH PLC 写的参数规格表：通道、起始地址、分配表、缺字段策略四项。首次调用时建好，之后一直复用
const QVector<abi::ParamSpec>& PlcWriteParams::specs() {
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
            s.strTip = QStringLiteral("往哪个 PLC 写：在工具面板的下拉里选方案里的 PLC 通道，没有就选「新建 PLC 通道…」");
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
            abi::ParamSpec s;                      // 20261031 ZJH 输出分配表
            s.strKey = QStringLiteral("rows");     // 20261031 ZJH 键名
            s.strLabel = QStringLiteral("输出分配表");  // 20261031 ZJH 显示名
            s.tier = abi::ParamTier::Field;        // 20261031 ZJH 现场层
            s.strGroup = QStringLiteral("映射");     // 20261031 ZJH 分组「映射」
            s.type = abi::ParamType::Text;         // 20261031 ZJH 文本类型：JSON 数组原文
            s.varDefault = QStringLiteral("[]");   // 20261031 ZJH 缺省空表
            // 20261101 ZJH P2-3（用户 11-01 现场走查：悬停给的是 JSON 示例、界面上不许出现 JSON）：说人话——写什么、怎么占地址、在哪编辑
            s.strTip = QStringLiteral("要写进 PLC 的结果，从起始地址起按顺序占寄存器（16 位格式占 1 个字、32 位占 2 个）。"
                                      "点工具面板里这一格打开表格：选结果、格式、倍率");
            v.push_back(s);                        // 20261031 ZJH 入表
        }
        {
            abi::ParamSpec s;                      // 20261031 ZJH 缺字段策略
            s.strKey = QStringLiteral("onMissing");  // 20261031 ZJH 键名
            s.strLabel = QStringLiteral("字段缺失时");    // 20261031 ZJH 显示名
            s.tier = abi::ParamTier::Expert;         // 20261031 ZJH 专家层
            s.strGroup = QStringLiteral("映射");       // 20261031 ZJH 分组「映射」
            s.type = abi::ParamType::Enum;           // 20261031 ZJH 枚举类型
            s.varDefault = QStringLiteral("fail");   // 20261031 ZJH 缺省整条失败
            s.lstEnumText = kMissText;               // 20261031 ZJH 两档显示文字
            s.lstEnumValue = kMissValue;             // 20261031 ZJH 两档存盘值
            // 20261031 ZJH 悬停提示：为什么缺省整条失败
            s.strTip = QStringLiteral("上游节点失败时结果表里没有该字段。缺省整条失败——"
                                      "补零会让 PLC 收到一个看着正常的 0");
            v.push_back(s);  // 20261031 ZJH 入表
        }
        return v;            // 20261031 ZJH 交出建好的规格表
    }();
    return vec;              // 20261031 ZJH 返回全进程共享的那一份
}

// 20261031 ZJH 取参数写进成员：值已由宿主按规格钳好，这里只取不校验（分配表到运行时才解析），恒返回真
bool PlcWriteParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    Q_UNUSED(pErr);  // 20261031 ZJH 不报错，出参不用
    m_strChannel = params.value(QStringLiteral("channel")).toString().trimmed();  // 20261031 ZJH 通道名，去首尾空白
    m_nAddress   = params.value(QStringLiteral("address"), 0).toInt();            // 20261031 ZJH 起始地址，缺省 0
    m_strRows    = params.value(QStringLiteral("rows"), QStringLiteral("[]")).toString();  // 20261031 ZJH 分配表原文，缺省空表
    // 20261031 ZJH 缺字段策略：只有 zero 算补零，其余一律整条失败
    m_onMissing  = params.value(QStringLiteral("onMissing"), QStringLiteral("fail")).toString()
                           == QLatin1String("zero") ? PlcOnMissing::Zero : PlcOnMissing::Fail;
    return true;  // 20261031 ZJH 接受
}

// 20261031 ZJH 把成员按键名写进 JSON 存配方
void PlcWriteParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("channel"), m_strChannel);  // 20261031 ZJH 通道名
    o.insert(QStringLiteral("address"), m_nAddress);    // 20261031 ZJH 起始地址
    o.insert(QStringLiteral("rows"), m_strRows);        // 20261031 ZJH 分配表原文
    // 20261031 ZJH 缺字段策略存英文短名
    o.insert(QStringLiteral("onMissing"),
             m_onMissing == PlcOnMissing::Zero ? QStringLiteral("zero") : QStringLiteral("fail"));
}

// 20261031 ZJH 从配方 JSON 直接读回（不经宿主校验），缺键取缺省
void PlcWriteParams::fromJson(const QJsonObject& o) {
    m_strChannel = o.value(QStringLiteral("channel")).toString().trimmed();  // 20261031 ZJH 通道名，去首尾空白
    m_nAddress   = o.value(QStringLiteral("address")).toInt(0);              // 20261031 ZJH 起始地址，缺省 0
    m_strRows    = o.value(QStringLiteral("rows")).toString(QStringLiteral("[]"));  // 20261031 ZJH 分配表原文，缺省空表
    // 20261031 ZJH 缺字段策略：只有 zero 算补零，缺键或其他一律整条失败
    m_onMissing  = o.value(QStringLiteral("onMissing")).toString(QStringLiteral("fail"))
                           == QLatin1String("zero") ? PlcOnMissing::Zero : PlcOnMissing::Fail;
}

}   // namespace quartz::tools
