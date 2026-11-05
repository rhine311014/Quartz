// 20261020 ZJH Q15a-T2 通讯插件的纯逻辑（见头文件；设计 docs/superpowers/specs/2026-10-20-quartz-q15a-comm-plugin-host-design.md R4–R10）
#include "CommPluginModel.h"
#include "Paths.h"              // 20261020 ZJH <root>/config
#include "SolutionInterface.h"  // 20261020 ZJH exposeTypeName（"BOOL" / "INT" / "DINT" / "REAL" / "STRING"）

#include <QCoreApplication>     // 20261020 ZJH translate（读不了配置这类给界面看的话）
#include <QDateTime>            // 20261020 ZJH 结果时间戳
#include <QDeadlineTimer>       // 20261020 ZJH 等事件的期限
#include <QDir>                 // 20261020 ZJH 建配置目录
#include <QFile>                // 20261020 ZJH 读配置
#include <QFileInfo>            // 20261020 ZJH 配置所在目录
#include <QJsonArray>           // 20261020 ZJH 实例表、参数声明、值
#include <QJsonDocument>        // 20261020 ZJH 解析 / 生成
#include <QRegularExpression>   // 20261020 ZJH 参数键的写法
#include <QSaveFile>            // 20261020 ZJH 写配置（先写临时文件再换名）
#include <QSet>                 // 20261020 ZJH 编号 / 键 / 名字去重
#include <QTimeZone>            // 20261020 ZJH UTC

#include <algorithm>   // 20261020 ZJH std::stable_sort
#include <cmath>       // 20261020 ZJH std::isfinite / std::floor
#include <limits>      // 20261020 ZJH qint32 的范围

namespace quartz::app {

namespace {   // 20261020 ZJH 本文件私有

// 20261020 ZJH 写原因、返回假（调用方一行写完）
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261020 ZJH 调用方要原因才写
    return false;               // 20261020 ZJH 统一返回假
}

// 20261020 ZJH 紧凑 JSON
QByteArray compact(const QJsonObject& o) {
    return QJsonDocument(o).toJson(QJsonDocument::Compact);   // 20261020 ZJH 一行、无多余空白
}

// 20261020 ZJH 一个 JSON 数是不是整数（有限、没有小数部分），是就写出来
bool integralOf(const QJsonValue& v, double* pOut) {
    if (!v.isDouble()) return false;           // 20261020 ZJH 不是数
    const double d = v.toDouble();             // 20261020 ZJH 取值
    if (!std::isfinite(d) || std::floor(d) != d) return false;   // 20261020 ZJH 无穷 / 带小数
    if (pOut) *pOut = d;                       // 20261020 ZJH 交出
    return true;                               // 20261020 ZJH 是整数
}

// 20261020 ZJH 认不得的键：提醒（strWhere = 「第 2 个实例」这类前缀；空 = 顶层）
void warnUnknownKeys(const QJsonObject& o, const QString& strWhere, const QSet<QString>& setKnown, QStringList* pWarnings) {
    // 20261020 ZJH 逐键核对（QJsonObject 按键名排序遍历，提醒顺序稳定）
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) {
        if (setKnown.contains(it.key())) continue;   // 20261020 ZJH 认得
        // 20261020 ZJH 认不得：进提醒（日志用，i18n: skip）
        if (pWarnings) *pWarnings << QStringLiteral("%1认不得的键「%2」：不管").arg(strWhere, it.key());   // i18n: skip
    }
}

// 20261020 ZJH 结果状态的对外写法
QString resultStateName(vision::LineResultState eState) {
    switch (eState) {  // 20261031 ZJH 按结果状态分
        case vision::LineResultState::None:       return QStringLiteral("None");  // 20261031 ZJH 没有结果
        case vision::LineResultState::Completed:  return QStringLiteral("Completed");  // 20261031 ZJH 已完成
        case vision::LineResultState::Processing: return QStringLiteral("Processing");  // 20261031 ZJH 处理中
        case vision::LineResultState::Aborted:    return QStringLiteral("Aborted");     // 20261031 ZJH 被中止
        case vision::LineResultState::Failed:     return QStringLiteral("Failed");      // 20261031 ZJH 失败
    }
    return QStringLiteral("None");   // 20261020 ZJH 兜底
}

// 20261020 ZJH 判定字的对外写法
QString judgeName(quint16 nJudge) {
    if (nJudge == vision::linejudge::kOk) return QStringLiteral("OK");   // 20261020 ZJH 合格
    if (nJudge == vision::linejudge::kNg) return QStringLiteral("NG");   // 20261020 ZJH 不合格
    return QStringLiteral("Unknown");                                    // 20261020 ZJH 失败 / 中止：没有判定
}

// 20261020 ZJH 墙钟毫秒 → ISO 8601 UTC（带毫秒，如 2026-10-20T01:02:03.456Z）；0 = null
QJsonValue isoOf(qint64 nMs) {
    if (nMs <= 0) return QJsonValue(QJsonValue::Null);   // 20261020 ZJH 没有
    // 20261020 ZJH UTC 规格（QTimeZone::UTC）才写成「Z」；QTimeZone::utc() 是时区写法，会写成「+00:00」
    return QDateTime::fromMSecsSinceEpoch(nMs, QTimeZone(QTimeZone::UTC)).toString(Qt::ISODateWithMs);
}

// 20261020 ZJH 一个开放值 → JSON（空 QVariant = null；单精度按 7 位有效数字写，免得 0.1f 写成 0.10000000149）
QJsonValue valueJson(const QVariant& v) {
    if (!v.isValid() || v.isNull()) return QJsonValue(QJsonValue::Null);   // 20261020 ZJH 没有值
    switch (v.typeId()) {  // 20261031 ZJH 按值的实际类型分
        case QMetaType::Bool:   return v.toBool();                                       // 20261020 ZJH BOOL
        case QMetaType::Int:  // 20261031 ZJH 整数类型都按 64 位整数写
        case QMetaType::Short:  // 20261031 ZJH 短整数
        case QMetaType::Long:   // 20261031 ZJH 长整数
        case QMetaType::LongLong:  // 20261031 ZJH 64 位整数
        case QMetaType::UInt:      // 20261031 ZJH 无符号整数
        case QMetaType::UShort:    // 20261031 ZJH 无符号短整数
        case QMetaType::ULong:     // 20261031 ZJH 无符号长整数
        case QMetaType::ULongLong: return static_cast<qint64>(v.toLongLong());          // 20261020 ZJH INT / DINT
        case QMetaType::Float:  return QString::number(v.toFloat(), 'g', 7).toDouble();   // 20261020 ZJH REAL（单精度）
        case QMetaType::Double: return v.toDouble();                                    // 20261020 ZJH 双精度
        default: break;                                                                 // 20261020 ZJH 其余按字符串
    }
    return v.toString();   // 20261020 ZJH STRING 及其它
}

// 20261020 ZJH 参数键的写法：字母或下划线开头，字母数字下划线点横线
const QRegularExpression& paramKeyRe() {
    static const QRegularExpression s_re(QStringLiteral("^[A-Za-z_][A-Za-z0-9_.\\-]*$"));   // 20261020 ZJH 编一次
    return s_re;   // 20261020 ZJH 返回共用的那一个
}

// 20261020 ZJH 类型的缺省值（没写 default 时）
QJsonValue typeDefault(const CommParamSpec& spec) {
    switch (spec.eType) {  // 20261031 ZJH 按参数类型给
        case CommParamType::Int:  // 20261031 ZJH 整数
        case CommParamType::Real: {  // 20261031 ZJH 实数，与整数同一段
            double d = 0.0;                                     // 20261020 ZJH 从 0 起
            if (spec.bHasMin && d < spec.dMin) d = spec.dMin;   // 20261020 ZJH 落进范围
            if (spec.bHasMax && d > spec.dMax) d = spec.dMax;   // 20261031 ZJH 超上限钳到上限
            if (spec.eType == CommParamType::Int) return static_cast<qint64>(std::floor(d));   // 20261020 ZJH 整数
            return d;                                           // 20261020 ZJH 实数
        }
        case CommParamType::Bool: return false;                 // 20261020 ZJH 不勾
        case CommParamType::Enum: return spec.vecItems.isEmpty() ? QJsonValue() : spec.vecItems.first().value;   // 20261020 ZJH 第一个选项
        case CommParamType::Text:  // 20261031 ZJH 文本
        case CommParamType::Password: return QString();         // 20261020 ZJH 空串
    }
    return QJsonValue();   // 20261020 ZJH 兜底
}

// 20261020 ZJH 一个值按声明合不合（合就写收拾后的值：整数存整数、越界钳）；pClamped = 被钳过
bool fitValue(const CommParamSpec& spec, const QJsonValue& v, QJsonValue* pOut, bool* pClamped) {
    if (pClamped) *pClamped = false;   // 20261020 ZJH 先当没钳
    switch (spec.eType) {              // 20261031 ZJH 按参数类型核
        case CommParamType::Int:       // 20261031 ZJH 整数
        case CommParamType::Real: {    // 20261031 ZJH 实数，与整数同一段
            double d = 0.0;   // 20261020 ZJH 数值
            if (spec.eType == CommParamType::Int) {     // 20261031 ZJH 整数参数
                if (!integralOf(v, &d)) return false;   // 20261020 ZJH 整数参数：要整数
            } else {          // 20261031 ZJH 实数参数
                if (!v.isDouble() || !std::isfinite(v.toDouble())) return false;   // 20261020 ZJH 实数参数：要有限的数
                d = v.toDouble();                       // 20261031 ZJH 取值
            }
            const double d0 = d;                                // 20261020 ZJH 钳之前
            if (spec.bHasMin && d < spec.dMin) d = spec.dMin;   // 20261020 ZJH 低于下限：钳
            if (spec.bHasMax && d > spec.dMax) d = spec.dMax;   // 20261020 ZJH 高于上限：钳
            if (pClamped) *pClamped = d != d0;                  // 20261020 ZJH 动过没有
            // 20261020 ZJH 整数存整数（钳到带小数的界时取整进范围）
            if (spec.eType == CommParamType::Int) {
                double dInt = std::floor(d);                                // 20261020 ZJH 往下取整
                if (spec.bHasMin && dInt < spec.dMin) dInt = std::ceil(d);   // 20261020 ZJH 取整掉出下限：往上取
                *pOut = static_cast<qint64>(dInt);  // 20261031 ZJH 交出整数
            } else {       // 20261031 ZJH 实数参数
                *pOut = d;  // 20261031 ZJH 交出实数
            }
            return true;   // 20261020 ZJH 合
        }
        case CommParamType::Bool:            // 20261031 ZJH 布尔
            if (!v.isBool()) return false;   // 20261020 ZJH 要布尔
            *pOut = v;                       // 20261031 ZJH 原样交出
            return true;                     // 20261031 ZJH 合
        case CommParamType::Text:            // 20261031 ZJH 文本
        case CommParamType::Password:          // 20261031 ZJH 密码，同文本
            if (!v.isString()) return false;   // 20261020 ZJH 要字符串
            *pOut = v;                       // 20261031 ZJH 原样交出
            return true;                     // 20261031 ZJH 合
        case CommParamType::Enum:            // 20261031 ZJH 枚举
            // 20261020 ZJH 要是某个选项的值
            for (const CommParamItem& it : spec.vecItems) {
                if (it.value == v) {    // 20261031 ZJH 值与某个选项相等
                    *pOut = it.value;   // 20261020 ZJH 用选项里那一份（数字统一写法）
                    return true;        // 20261031 ZJH 合
                }
            }
            return false;   // 20261020 ZJH 不在选项里
    }
    return false;   // 20261020 ZJH 兜底
}

// 20261020 ZJH 校验级别统一写法：info / warning / error（"warn" 当 warning；别的当 info）
QString levelOf(const QString& s) {
    const QString t = s.trimmed().toLower();                                       // 20261020 ZJH 不分大小写
    if (t == QStringLiteral("error")) return QStringLiteral("error");               // 20261020 ZJH 错误
    if (t == QStringLiteral("warning") || t == QStringLiteral("warn")) return QStringLiteral("warning");   // 20261020 ZJH 警告
    return QStringLiteral("info");                                                 // 20261020 ZJH 其余
}

// 20261020 ZJH 动作名表（码同 MERLIC / Quartz 命令码 1–9）
struct ActionRow {
    const char*         szName;   // 20261020 ZJH 对外名字
    vision::LineCommand eCmd;     // 20261020 ZJH 命令
};
// 20261031 ZJH 插件能发的动作：对外名字与产线命令一一对应
constexpr ActionRow kActions[] = {
    {"SelectModeAutomatic", vision::LineCommand::SelectModeAutomatic},  // 20261031 ZJH 选自动模式
    {"PrepareRecipe", vision::LineCommand::PrepareRecipe},
    {"UnprepareRecipe", vision::LineCommand::UnprepareRecipe},
    {"StartSingleJob", vision::LineCommand::StartSingleJob},
    {"StartContinuous", vision::LineCommand::StartContinuous},
    {"Halt", vision::LineCommand::Halt},
    {"Reset", vision::LineCommand::Reset},
    {"Stop", vision::LineCommand::Stop},
    {"Abort", vision::LineCommand::Abort},
};

// 20261020 ZJH 测量号 / 零件号：缺 / null = 不带；要字符串、不超过上限
bool idField(const QJsonObject& o, const char* szKey, QString* pOut, QString* pWhy) {
    const QJsonValue v = o.value(QLatin1String(szKey));   // 20261020 ZJH 取字段
    if (v.isUndefined() || v.isNull()) return true;        // 20261020 ZJH 没带
    // 20261020 ZJH 不是字符串：拒（插件拼错了类型，别悄悄转）
    if (!v.isString()) return fail(pWhy, QStringLiteral("%1 要是字符串").arg(QLatin1String(szKey)));   // i18n: skip（给插件）
    const QString s = v.toString();   // 20261020 ZJH 原文
    // 20261020 ZJH 太长：拒
    if (s.size() > kCommIdMaxChars) return fail(pWhy, QStringLiteral("%1 超过 %2 个字符").arg(QLatin1String(szKey)).arg(kCommIdMaxChars));   // i18n: skip（给插件）
    *pOut = s;      // 20261020 ZJH 交出
    return true;    // 20261020 ZJH 合
}

}   // namespace

// ===========================================================================
// 访问等级
// ===========================================================================
QString commAccessName(quint32 nAccess) {
    const quint32 n = nAccess & kCommAccessBoth;                 // 20261020 ZJH 只看认得的两位
    if (n == kCommAccessBoth) return QStringLiteral("both");     // 20261020 ZJH 两样
    if (n == kCommAccessControl) return QStringLiteral("control");   // 20261020 ZJH 只控制
    if (n == kCommAccessMonitor) return QStringLiteral("monitor");   // 20261020 ZJH 只监视
    return QStringLiteral("none");                               // 20261020 ZJH 都没有
}

// 20261031 ZJH 访问等级文字转位，认不出返回假
bool commAccessFromName(const QString& strName, quint32* pOut) {
    const QString s = strName.trimmed().toLower();   // 20261020 ZJH 不分大小写
    quint32 n = 0;                                   // 20261020 ZJH 结果
    if (s == QStringLiteral("monitor")) n = kCommAccessMonitor;        // 20261020 ZJH 监视
    else if (s == QStringLiteral("control")) n = kCommAccessControl;   // 20261020 ZJH 控制
    else if (s == QStringLiteral("both")) n = kCommAccessBoth;         // 20261020 ZJH 两样
    else return false;                                                 // 20261020 ZJH 认不出
    if (pOut) *pOut = n;   // 20261020 ZJH 交出
    return true;           // 20261020 ZJH 认出了
}

// ===========================================================================
// 机器级配置
// ===========================================================================
bool commLogLevelFromName(const QString& strName, int* pLevel) {
    const QString s = strName.trimmed().toLower();   // 20261020 ZJH 不分大小写
    int n = -1;                                      // 20261020 ZJH 结果
    if (s == QStringLiteral("debug")) n = QUARTZ_COMM_LOG_DEBUG;                                     // 20261020 ZJH 调试
    else if (s == QStringLiteral("info")) n = QUARTZ_COMM_LOG_INFO;                                  // 20261020 ZJH 信息
    else if (s == QStringLiteral("warning") || s == QStringLiteral("warn")) n = QUARTZ_COMM_LOG_WARN;   // 20261020 ZJH 警告
    else if (s == QStringLiteral("error")) n = QUARTZ_COMM_LOG_ERROR;                                // 20261020 ZJH 错误
    else return false;                                                                               // 20261020 ZJH 认不出
    if (pLevel) *pLevel = n;   // 20261020 ZJH 交出
    return true;               // 20261020 ZJH 认出了
}

// 20261031 ZJH 解析通讯插件配置对象：坏的实例跳过并提醒，编号去重补号、名字补齐去重
bool parseCommPluginsConfig(const QJsonObject& o, CommPluginsConfig* pOut, QString* pErr) {
    if (!pOut) return false;      // 20261020 ZJH 没给出参：调用方接错
    *pOut = CommPluginsConfig{};  // 20261020 ZJH 先回空（没有实例）
    if (o.isEmpty()) return true;  // 20261020 ZJH 空对象 = 没有实例
    warnUnknownKeys(o, QString(), {QStringLiteral("instances")}, &pOut->lstWarnings);   // 20261020 ZJH 顶层只认 instances
    const QJsonValue vInst = o.value(QStringLiteral("instances"));   // 20261020 ZJH 实例表
    // 20261020 ZJH 没写 instances：没有实例（提醒一句）
    if (vInst.isUndefined()) {
        pOut->lstWarnings << QStringLiteral("没写 instances：没有通讯插件实例");   // i18n: skip（日志）
        return true;  // 20261031 ZJH 不算错
    }
    // 20261020 ZJH 不是数组：整份拒（多半是手改坏了，别当成「没有实例」悄悄过去）
    if (!vInst.isArray()) return fail(pErr, QCoreApplication::translate("CommPluginModel", "通讯插件配置的 instances 不是数组"));
    const QJsonArray arr = vInst.toArray();   // 20261020 ZJH 实例数组
    QVector<CommInstanceConfig> vec;           // 20261020 ZJH 读出来的（编号待定）
    QVector<bool> vecNeedId;                   // 20261020 ZJH 这一个要不要补号
    // 20261031 ZJH 实例对象里认得的键
    const QSet<QString> setKeys = {QStringLiteral("id"), QStringLiteral("plugin"), QStringLiteral("name"), QStringLiteral("enabled"),
                                   QStringLiteral("access"), QStringLiteral("logLevel"), QStringLiteral("params")};   // 20261020 ZJH 实例认的键
    // 20261020 ZJH 第一遍：逐个读，坏的跳过
    for (int i = 0; i < arr.size(); ++i) {
        const QString strWhere = QStringLiteral("第 %1 个实例：").arg(i + 1);   // 20261020 ZJH 提醒前缀（i18n: skip）
        // 20261020 ZJH 不是对象：跳过
        if (!arr.at(i).isObject()) {
            pOut->lstWarnings << strWhere + QStringLiteral("不是对象，跳过");   // i18n: skip
            continue;
        }
        const QJsonObject e = arr.at(i).toObject();   // 20261020 ZJH 这一个
        warnUnknownKeys(e, strWhere, setKeys, &pOut->lstWarnings);   // 20261020 ZJH 认不得的键
        CommInstanceConfig c;   // 20261020 ZJH 读出来的
        c.strPlugin = e.value(QStringLiteral("plugin")).toString().trimmed();   // 20261020 ZJH 插件名
        // 20261020 ZJH 没写插件：跳过（不知道该用谁）
        if (c.strPlugin.isEmpty()) {
            pOut->lstWarnings << strWhere + QStringLiteral("没写 plugin，跳过");   // i18n: skip
            continue;
        }
        double dId = 0.0;   // 20261020 ZJH 写的编号
        const QJsonValue vId = e.value(QStringLiteral("id"));  // 20261031 ZJH 编号字段
        bool bNeed = true;  // 20261020 ZJH 要补号
        // 20261020 ZJH 编号要是 ≥ 1 的整数（超过 qint32 范围也算写坏）
        if (integralOf(vId, &dId) && dId >= 1.0 && dId <= static_cast<double>(std::numeric_limits<qint32>::max())) {
            c.nId = static_cast<int>(dId);   // 20261020 ZJH 用写的
            bNeed = false;                   // 20261031 ZJH 不用补号
        } else if (!vId.isUndefined()) {     // 20261031 ZJH 写了却不是正整数
            pOut->lstWarnings << strWhere + QStringLiteral("id 不是正整数，补一个");   // i18n: skip
        }
        // 20261020 ZJH 名字：去首尾空白、超长截断
        c.strName = e.value(QStringLiteral("name")).toString().trimmed();
        if (c.strName.size() > kCommNameMaxChars) {          // 20261031 ZJH 名字超长
            c.strName = c.strName.left(kCommNameMaxChars);   // 20261020 ZJH 截断
            pOut->lstWarnings << strWhere + QStringLiteral("name 超过 %1 个字符，截断").arg(kCommNameMaxChars);   // i18n: skip
        }
        // 20261020 ZJH enabled：缺 = 不启用；写成别的类型 = 不启用并提醒
        const QJsonValue vEn = e.value(QStringLiteral("enabled"));
        if (vEn.isBool()) c.bEnabled = vEn.toBool();  // 20261031 ZJH 写了布尔才用
        else if (!vEn.isUndefined()) pOut->lstWarnings << strWhere + QStringLiteral("enabled 不是 true / false，按不启用");   // i18n: skip
        // 20261020 ZJH access：缺 = monitor；认不出 = monitor 并提醒（往小里收：别因为写错把控制权放出去）
        const QJsonValue vAcc = e.value(QStringLiteral("access"));
        if (!vAcc.isUndefined() && !commAccessFromName(vAcc.toString(), &c.nAccess)) {  // 20261031 ZJH 写了却认不出
            c.nAccess = kCommAccessMonitor;  // 20261031 ZJH 往小里收：只给监视
            pOut->lstWarnings << strWhere + QStringLiteral("access 认不出，按 monitor");   // i18n: skip
        }
        // 20261020 ZJH logLevel：缺 = info；认不出 = info 并提醒
        const QJsonValue vLv = e.value(QStringLiteral("logLevel"));
        int nLevel = QUARTZ_COMM_LOG_INFO;   // 20261020 ZJH 只为核对写法
        if (!vLv.isUndefined()) {            // 20261031 ZJH 写了才核
            if (commLogLevelFromName(vLv.toString(), &nLevel)) {      // 20261031 ZJH 认得
                c.strLogLevel = vLv.toString().trimmed().toLower();   // 20261020 ZJH 统一小写
                if (c.strLogLevel == QStringLiteral("warn")) c.strLogLevel = QStringLiteral("warning");   // 20261020 ZJH 统一写法
            } else {  // 20261031 ZJH 认不出：用缺省 info
                pOut->lstWarnings << strWhere + QStringLiteral("logLevel 认不出，按 info");   // i18n: skip
            }
        }
        // 20261020 ZJH params：缺 = 空；不是对象 = 空并提醒（起实例前按声明补缺省）
        const QJsonValue vPar = e.value(QStringLiteral("params"));
        if (vPar.isObject()) c.objParams = vPar.toObject();  // 20261031 ZJH 是对象才用
        else if (!vPar.isUndefined()) pOut->lstWarnings << strWhere + QStringLiteral("params 不是对象，按空");   // i18n: skip
        vec.push_back(c);           // 20261020 ZJH 收下
        vecNeedId.push_back(bNeed);  // 20261020 ZJH 记下要不要补号
    }
    // 20261020 ZJH 第二遍：编号去重（先到先得；后来重号的与没写的一起补在最大号之后）
    QSet<int> setUsed;   // 20261020 ZJH 已占的号
    int nMax = 0;        // 20261020 ZJH 最大号
    for (int i = 0; i < vec.size(); ++i) {  // 20261031 ZJH 逐个看已写编号
        if (vecNeedId[i]) continue;   // 20261020 ZJH 没写的：待补
        // 20261020 ZJH 重号：改成待补并提醒
        if (setUsed.contains(vec[i].nId)) {
            pOut->lstWarnings << QStringLiteral("实例编号 %1 重复：后面那个（%2）改号").arg(vec[i].nId).arg(vec[i].strPlugin);   // i18n: skip
            vecNeedId[i] = true;              // 20261031 ZJH 记成待补号
            continue;
        }
        setUsed.insert(vec[i].nId);           // 20261020 ZJH 占号
        nMax = std::max(nMax, vec[i].nId);    // 20261020 ZJH 记最大
    }
    // 20261020 ZJH 补号（最大号已经顶到 qint32 上限的极端情况：从 1 起找空号）
    for (int i = 0; i < vec.size(); ++i) {
        if (!vecNeedId[i]) continue;   // 20261020 ZJH 有号
        int nNew = nMax < std::numeric_limits<qint32>::max() ? nMax + 1 : 1;   // 20261020 ZJH 候选
        while (setUsed.contains(nNew)) ++nNew;   // 20261020 ZJH 跳过占了的
        vec[i].nId = nNew;                        // 20261020 ZJH 补上
        setUsed.insert(nNew);                     // 20261031 ZJH 占号
        nMax = std::max(nMax, nNew);              // 20261031 ZJH 更新最大号
        pOut->lstWarnings << QStringLiteral("实例（%1）编号补成 %2").arg(vec[i].strPlugin).arg(nNew);   // i18n: skip
    }
    // 20261020 ZJH 按编号排（稳定：同号不会有了）
    std::stable_sort(vec.begin(), vec.end(), [](const CommInstanceConfig& a, const CommInstanceConfig& b) { return a.nId < b.nId; });
    // 20261020 ZJH 第三遍：名字空补「<插件> <编号>」、重名（不分大小写）后来的加「 #编号」——审计里「插件:<实例名>」要认得出是哪一个
    QSet<QString> setNames;   // 20261020 ZJH 已用的名字（小写）
    for (CommInstanceConfig& c : vec) {  // 20261031 ZJH 逐个实例补名、去重名
        if (c.strName.isEmpty()) c.strName = QStringLiteral("%1 %2").arg(c.strPlugin).arg(c.nId);   // 20261020 ZJH 缺省名
        // 20261020 ZJH 重名：加编号并提醒
        if (setNames.contains(c.strName.toLower())) {
            const QString strOld = c.strName;   // 20261020 ZJH 原名
            c.strName = QStringLiteral("%1 #%2").arg(c.strName).arg(c.nId);  // 20261031 ZJH 加上编号区分
            pOut->lstWarnings << QStringLiteral("实例名「%1」重复：编号 %2 那个改叫「%3」").arg(strOld).arg(c.nId).arg(c.strName);   // i18n: skip
        }
        setNames.insert(c.strName.toLower());   // 20261020 ZJH 占名
    }
    pOut->vecInstances = vec;   // 20261020 ZJH 交出
    return true;                // 20261020 ZJH 读成了
}

// 20261031 ZJH 配置对象写回 JSON：键与读的一一对应
QJsonObject commPluginsConfigToJson(const CommPluginsConfig& cfg) {
    QJsonArray arr;   // 20261020 ZJH 实例表
    // 20261020 ZJH 逐个写（键与读的一一对应）
    for (const CommInstanceConfig& c : cfg.vecInstances) {
        arr.append(QJsonObject{{QStringLiteral("id"), c.nId},  // 20261031 ZJH 每个实例一个对象
                               {QStringLiteral("plugin"), c.strPlugin},
                               {QStringLiteral("name"), c.strName},
                               {QStringLiteral("enabled"), c.bEnabled},
                               {QStringLiteral("access"), commAccessName(c.nAccess)},
                               {QStringLiteral("logLevel"), c.strLogLevel},
                               {QStringLiteral("params"), c.objParams}});
    }
    return QJsonObject{{QStringLiteral("instances"), arr}};   // 20261020 ZJH 顶层
}

// 20261031 ZJH 读通讯插件配置文件：没有文件 = 没有实例，读不了或不是 JSON 就拒
bool loadCommPluginsConfig(const QString& strPath, CommPluginsConfig* pOut, QString* pErr) {
    if (!pOut) return false;      // 20261020 ZJH 没给出参
    *pOut = CommPluginsConfig{};  // 20261020 ZJH 先回空
    QFile f(strPath);             // 20261020 ZJH 配置文件
    if (!f.exists()) return true;  // 20261020 ZJH 没有文件 = 没有实例（今天的行为）
    // 20261020 ZJH 打不开：拒（带系统给的原因）
    if (!f.open(QIODevice::ReadOnly)) return fail(pErr, QCoreApplication::translate("CommPluginModel", "通讯插件配置读不了：%1").arg(f.errorString()));
    QJsonParseError je;   // 20261020 ZJH 解析错误
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &je);   // 20261020 ZJH 整份读进来
    // 20261020 ZJH 不是合法 JSON 对象：拒
    if (je.error != QJsonParseError::NoError || !doc.isObject()) {
        return fail(pErr, QCoreApplication::translate("CommPluginModel", "通讯插件配置不是合法的 JSON 对象：%1").arg(je.errorString()));  // 20261031 ZJH 带上解析错误
    }
    return parseCommPluginsConfig(doc.object(), pOut, pErr);   // 20261020 ZJH 按键读、修复
}

// 20261031 ZJH 写通讯插件配置文件：先写临时文件再换名，失败不动原文件
bool saveCommPluginsConfig(const QString& strPath, const CommPluginsConfig& cfg, QString* pErr) {
    QDir().mkpath(QFileInfo(strPath).absolutePath());   // 20261020 ZJH 目录不在先建
    QSaveFile f(strPath);   // 20261020 ZJH 先写临时文件、commit 时换名
    // 20261020 ZJH 打不开：拒
    if (!f.open(QIODevice::WriteOnly)) return fail(pErr, QCoreApplication::translate("CommPluginModel", "通讯插件配置写不了：%1").arg(f.errorString()));
    f.write(QJsonDocument(commPluginsConfigToJson(cfg)).toJson(QJsonDocument::Indented));   // 20261020 ZJH 缩进写，现场好看好改
    // 20261020 ZJH 换名失败：拒（原文件不动）
    if (!f.commit()) return fail(pErr, QCoreApplication::translate("CommPluginModel", "通讯插件配置写不了：%1").arg(f.errorString()));
    return true;   // 20261020 ZJH 写成了
}

// 20261031 ZJH 通讯插件配置文件的完整路径
QString commPluginsConfigPath() {
    return foundation::Paths::config() + QStringLiteral("/comm_plugins.json");   // 20261020 ZJH <root>/config/comm_plugins.json
}

// 20261031 ZJH 给新实例取一个没占的编号
int commNextInstanceId(const CommPluginsConfig& cfg) {
    int nMax = 0;          // 20261020 ZJH 现有最大号
    QSet<int> setUsed;     // 20261020 ZJH 占了的号
    for (const CommInstanceConfig& c : cfg.vecInstances) {  // 20261031 ZJH 逐个已有实例
        nMax = std::max(nMax, c.nId);   // 20261020 ZJH 找最大
        setUsed.insert(c.nId);          // 20261031 ZJH 占号
    }
    if (nMax < std::numeric_limits<qint32>::max()) return nMax + 1;   // 20261020 ZJH 下一个
    // 20261020 ZJH Q15a 评审 A-M5：最大号顶到上限（+1 会溢出成负数）：从 1 起找空号
    int nNew = 1;
    while (setUsed.contains(nNew)) ++nNew;  // 20261031 ZJH 跳过占了的
    return nNew;  // 20261031 ZJH 空号
}

// ===========================================================================
// 声明式参数
// ===========================================================================
QString commParamTypeName(CommParamType eType) {
    // 20261031 ZJH 参数类型的对外写法
    switch (eType) {
        case CommParamType::Int:      return QStringLiteral("int");  // 20261031 ZJH 整数
        case CommParamType::Real:     return QStringLiteral("real");  // 20261031 ZJH 实数
        case CommParamType::Bool:     return QStringLiteral("bool");  // 20261031 ZJH 开关
        case CommParamType::Text:     return QStringLiteral("text");  // 20261031 ZJH 文本
        case CommParamType::Password: return QStringLiteral("password");  // 20261031 ZJH 密码
        case CommParamType::Enum:     return QStringLiteral("enum");      // 20261031 ZJH 枚举
    }
    return QStringLiteral("text");   // 20261020 ZJH 兜底
}

// 20261031 ZJH 解析插件报的参数声明 JSON：坏项跳过并提醒，补齐缺省值
bool parseCommParamSpecs(const QByteArray& json, QVector<CommParamSpec>* pOut, QStringList* pWarnings, QString* pErr) {
    if (!pOut) return false;   // 20261020 ZJH 没给出参
    pOut->clear();             // 20261020 ZJH 先清
    if (json.trimmed().isEmpty()) return true;   // 20261020 ZJH 没有参数
    QJsonParseError je;        // 20261020 ZJH 解析错误
    const QJsonDocument doc = QJsonDocument::fromJson(json, &je);                       // 20261031 ZJH 解析
    // 20261020 ZJH 整份不是数组：拒（插件写坏了）
    if (je.error != QJsonParseError::NoError || !doc.isArray()) {
        return fail(pErr, QStringLiteral("参数声明不是 JSON 数组：%1").arg(je.errorString()));   // i18n: skip（插件作者看日志）
    }
    const QJsonArray arr = doc.array();   // 20261020 ZJH 声明数组
    QSet<QString> setKeys;                // 20261020 ZJH 已有的键
    // 20261020 ZJH 逐项读，坏的跳过并提醒
    for (int i = 0; i < arr.size(); ++i) {
        const QString strWhere = QStringLiteral("参数声明第 %1 项：").arg(i + 1);   // 20261020 ZJH 提醒前缀（i18n: skip）
        // 20261020 ZJH 不是对象：跳过
        if (!arr.at(i).isObject()) {
            if (pWarnings) *pWarnings << strWhere + QStringLiteral("不是对象，跳过");   // i18n: skip
            continue;
        }
        const QJsonObject e = arr.at(i).toObject();   // 20261020 ZJH 这一项
        CommParamSpec s;   // 20261020 ZJH 读出来的
        s.strKey = e.value(QStringLiteral("key")).toString();  // 20261031 ZJH 参数键
        // 20261020 ZJH 键写法不对：跳过
        if (!paramKeyRe().match(s.strKey).hasMatch()) {
            if (pWarnings) *pWarnings << strWhere + QStringLiteral("key「%1」写法不对，跳过").arg(s.strKey);   // i18n: skip
            continue;
        }
        // 20261020 ZJH 键重复：后来的跳过
        if (setKeys.contains(s.strKey)) {
            if (pWarnings) *pWarnings << strWhere + QStringLiteral("key「%1」重复，跳过").arg(s.strKey);   // i18n: skip
            continue;
        }
        // 20261020 ZJH 类型：必须写、要认得
        const QString strType = e.value(QStringLiteral("type")).toString().trimmed().toLower();
        bool bTypeOk = false;   // 20261020 ZJH 认出来没有
        for (CommParamType t : {CommParamType::Int, CommParamType::Real, CommParamType::Bool, CommParamType::Text, CommParamType::Password, CommParamType::Enum}) {  // 20261031 ZJH 逐个类型名比
            if (commParamTypeName(t) == strType) {  // 20261031 ZJH 对上了
                s.eType = t;     // 20261020 ZJH 认出
                bTypeOk = true;  // 20261031 ZJH 认出了
                break;
            }
        }
        if (!bTypeOk) {  // 20261031 ZJH 认不出
            if (pWarnings) *pWarnings << strWhere + QStringLiteral("「%1」的 type「%2」认不出，跳过").arg(s.strKey, strType);   // i18n: skip
            continue;
        }
        // 20261020 ZJH 显示用的几个字符串（不是字符串的不管）
        s.strTitle = e.value(QStringLiteral("title")).toString();
        s.strCategory = e.value(QStringLiteral("category")).toString();  // 20261031 ZJH 分组名
        s.strSuffix = e.value(QStringLiteral("suffix")).toString();      // 20261031 ZJH 单位后缀
        s.strHint = e.value(QStringLiteral("hint")).toString();          // 20261031 ZJH 悬停提示
        // 20261020 ZJH Q15f 评审 B-I3：控件提示（只认 text 的 directory / file；别的提醒后忽略，参数照常可用）
        const QString strWidget = e.value(QStringLiteral("widget")).toString().trimmed().toLower();   // 20261020 ZJH 写的提示
        if (!strWidget.isEmpty()) {   // 20261020 ZJH 写了
            if (s.eType == CommParamType::Text && (strWidget == QStringLiteral("directory") || strWidget == QStringLiteral("file"))) {    // 20261031 ZJH 只有文本类型认目录与文件两种
                s.strWidget = strWidget;   // 20261020 ZJH 认得
            } else if (pWarnings) {   // 20261020 ZJH 认不出 / 类型不对：提醒（不跳过这一项）
                *pWarnings << strWhere + QStringLiteral("「%1」的 widget「%2」认不出（只有 text 的 directory / file），忽略").arg(s.strKey, strWidget);   // i18n: skip
            }
        }
        // 20261020 ZJH 数值类型的范围与步长
        if (s.eType == CommParamType::Int || s.eType == CommParamType::Real) {
            const QJsonValue vMin = e.value(QStringLiteral("min"));   // 20261020 ZJH 下限
            const QJsonValue vMax = e.value(QStringLiteral("max"));   // 20261020 ZJH 上限
            if (vMin.isDouble() && std::isfinite(vMin.toDouble())) { s.bHasMin = true; s.dMin = vMin.toDouble(); }  // 20261031 ZJH 有限的数才当下限
            if (vMax.isDouble() && std::isfinite(vMax.toDouble())) { s.bHasMax = true; s.dMax = vMax.toDouble(); }  // 20261031 ZJH 有限的数才当上限
            // 20261020 ZJH 下限大于上限：两个都不要（写反了，宁可不钳也别钳错）
            if (s.bHasMin && s.bHasMax && s.dMin > s.dMax) {
                s.bHasMin = s.bHasMax = false;  // 20261031 ZJH 两个界都不要
                if (pWarnings) *pWarnings << strWhere + QStringLiteral("「%1」min 大于 max，范围不要了").arg(s.strKey);   // i18n: skip
            }
            const QJsonValue vStep = e.value(QStringLiteral("step"));   // 20261020 ZJH 步长
            if (vStep.isDouble() && std::isfinite(vStep.toDouble()) && vStep.toDouble() > 0.0) s.dStep = vStep.toDouble();  // 20261031 ZJH 正的有限数才当步长
        }
        // 20261020 ZJH 枚举的选项：[{value, title}] 或直接写值；值要是字符串或数字、不重复
        if (s.eType == CommParamType::Enum) {
            const QJsonArray arrItems = e.value(QStringLiteral("items")).toArray();   // 20261020 ZJH 选项数组
            for (const QJsonValue& vIt : arrItems) {  // 20261031 ZJH 逐个选项
                CommParamItem it;   // 20261020 ZJH 一个选项
                if (vIt.isObject()) {                 // 20261031 ZJH 对象写法
                    it.value = vIt.toObject().value(QStringLiteral("value"));     // 20261020 ZJH 值
                    it.strTitle = vIt.toObject().value(QStringLiteral("title")).toString();   // 20261020 ZJH 显示
                } else {              // 20261031 ZJH 直接写值
                    it.value = vIt;   // 20261020 ZJH 直接写值
                }
                if (!it.value.isString() && !it.value.isDouble()) continue;   // 20261020 ZJH 值不合：不要
                bool bDup = false;   // 20261020 ZJH 重了没有
                for (const CommParamItem& o : s.vecItems) bDup = bDup || o.value == it.value;  // 20261031 ZJH 已有选项里有相等的就算重
                if (!bDup) s.vecItems.push_back(it);   // 20261020 ZJH 收下
            }
            // 20261020 ZJH 一个选项都没有：跳过整项
            if (s.vecItems.isEmpty()) {
                if (pWarnings) *pWarnings << strWhere + QStringLiteral("「%1」是 enum 却没有可用的 items，跳过").arg(s.strKey);   // i18n: skip
                continue;
            }
        }
        // 20261020 ZJH 缺省值：没写 = 类型缺省；写了但不合 = 类型缺省并提醒；数值越界钳并提醒
        const QJsonValue vDef = e.value(QStringLiteral("default"));
        s.defVal = typeDefault(s);   // 20261020 ZJH 先放类型缺省
        if (!vDef.isUndefined()) {    // 20261031 ZJH 写了缺省值才核
            QJsonValue vFit;          // 20261020 ZJH 收拾后的
            bool bClamped = false;    // 20261020 ZJH 钳过没有
            if (fitValue(s, vDef, &vFit, &bClamped)) {  // 20261031 ZJH 合就用收拾后的
                s.defVal = vFit;      // 20261020 ZJH 用写的
                if (bClamped && pWarnings) *pWarnings << strWhere + QStringLiteral("「%1」的 default 越界，钳进范围").arg(s.strKey);   // i18n: skip
            } else if (pWarnings) {   // 20261031 ZJH 不合
                *pWarnings << strWhere + QStringLiteral("「%1」的 default 与 type 不符，用类型缺省").arg(s.strKey);   // i18n: skip
            }
        }
        setKeys.insert(s.strKey);   // 20261020 ZJH 占键
        pOut->push_back(s);         // 20261020 ZJH 收下
    }
    return true;   // 20261020 ZJH 读成了
}

// 20261031 ZJH 按声明收拾一份参数：去掉没声明的，缺的补缺省，不合的取缺省，越界的钳
QJsonObject tidyCommParams(const QVector<CommParamSpec>& vecSpecs, const QJsonObject& objIn, QStringList* pWarnings) {
    QJsonObject out;          // 20261020 ZJH 收拾后的
    QSet<QString> setKeys;    // 20261020 ZJH 声明过的键
    for (const CommParamSpec& s : vecSpecs) setKeys.insert(s.strKey);   // 20261020 ZJH 收集
    // 20261020 ZJH 没声明的键：去掉并提醒（只说键名：值可能是密码）
    for (auto it = objIn.constBegin(); it != objIn.constEnd(); ++it) {
        if (!setKeys.contains(it.key()) && pWarnings) *pWarnings << QStringLiteral("参数「%1」插件没声明：去掉").arg(it.key());   // i18n: skip
    }
    // 20261020 ZJH 逐项按声明收拾
    for (const CommParamSpec& s : vecSpecs) {
        const QJsonValue v = objIn.value(s.strKey);   // 20261020 ZJH 写的值
        if (v.isUndefined()) {                // 20261031 ZJH 没写这一项
            out.insert(s.strKey, s.defVal);   // 20261020 ZJH 缺：补缺省（不提醒：新加的参数本来就该这样）
            continue;
        }
        QJsonValue vFit;          // 20261020 ZJH 收拾后的
        bool bClamped = false;    // 20261020 ZJH 钳过没有
        // 20261020 ZJH 不合：取缺省并提醒
        if (!fitValue(s, v, &vFit, &bClamped)) {
            out.insert(s.strKey, s.defVal);  // 20261031 ZJH 不合：用声明的缺省值
            if (pWarnings) *pWarnings << QStringLiteral("参数「%1」不合（要 %2）：取缺省").arg(s.strKey, commParamTypeName(s.eType));   // i18n: skip
            continue;
        }
        if (bClamped && pWarnings) *pWarnings << QStringLiteral("参数「%1」越界：钳进范围").arg(s.strKey);   // i18n: skip
        out.insert(s.strKey, vFit);   // 20261020 ZJH 合：用收拾后的
    }
    return out;   // 20261020 ZJH 交出
}

// ===========================================================================
// 校验结果
// ===========================================================================
bool CommValidation::hasError() const {
    // 20261031 ZJH 逐条整体消息看有没有错误级
    for (const CommValidateMessage& m : vecMessages) {
        if (m.strLevel == QStringLiteral("error")) return true;   // 20261020 ZJH 整体有错
    }
    // 20261031 ZJH 逐个字段看有没有错误级
    for (auto it = mapFields.constBegin(); it != mapFields.constEnd(); ++it) {
        if (it.value() == QStringLiteral("error")) return true;   // 20261020 ZJH 单项有错
    }
    return false;   // 20261020 ZJH 没有错
}

// 20261031 ZJH 解析插件 validate 回的 JSON：整体消息、单项级别、压灰的键
bool parseCommValidation(const QByteArray& json, CommValidation* pOut) {
    if (!pOut) return false;            // 20261020 ZJH 没给出参
    *pOut = CommValidation{};           // 20261020 ZJH 先清
    if (json.trimmed().isEmpty()) return true;   // 20261020 ZJH 没有消息
    QJsonParseError je;                 // 20261020 ZJH 解析错误
    const QJsonDocument doc = QJsonDocument::fromJson(json, &je);                // 20261031 ZJH 解析
    if (je.error != QJsonParseError::NoError || !doc.isObject()) return false;   // 20261020 ZJH 不是对象
    const QJsonObject o = doc.object();  // 20261020 ZJH 校验结论
    // 20261020 ZJH 整体消息：{level, text} 或直接一句话（当 info）
    for (const QJsonValue& v : o.value(QStringLiteral("messages")).toArray()) {
        CommValidateMessage m;   // 20261020 ZJH 一条
        if (v.isObject()) {      // 20261031 ZJH 对象写法
            m.strLevel = levelOf(v.toObject().value(QStringLiteral("level")).toString());  // 20261031 ZJH 级别归一成 error、warning 或 info
            m.strText = v.toObject().value(QStringLiteral("text")).toString();             // 20261031 ZJH 消息文字
        } else if (v.isString()) {  // 20261031 ZJH 只写一句话
            m.strLevel = QStringLiteral("info");  // 20261031 ZJH 当 info
            m.strText = v.toString();             // 20261031 ZJH 那句话就是文字
        } else {        // 20261031 ZJH 别的类型
            continue;   // 20261020 ZJH 别的：不要
        }
        pOut->vecMessages.push_back(m);   // 20261020 ZJH 收下
    }
    // 20261020 ZJH 单项级别
    const QJsonObject oFields = o.value(QStringLiteral("fields")).toObject();
    for (auto it = oFields.constBegin(); it != oFields.constEnd(); ++it) pOut->mapFields.insert(it.key(), levelOf(it.value().toString()));  // 20261031 ZJH 逐个字段收级别
    // 20261020 ZJH 压灰的键
    for (const QJsonValue& v : o.value(QStringLiteral("disabled")).toArray()) {
        if (v.isString()) pOut->lstDisabled << v.toString();  // 20261031 ZJH 只收字符串
    }
    return true;   // 20261020 ZJH 读成了
}

// 20261031 ZJH 拼插件 start 与 validate 收的配置：编号、名字、授予的访问等级、日志级别、收拾过的参数
QByteArray commStartConfigJson(const CommInstanceConfig& cfg, quint32 nGrantedAccess, const QJsonObject& objTidyParams) {
    // 20261031 ZJH 键名与插件 SDK 约定一致
    return compact(QJsonObject{{QStringLiteral("id"), cfg.nId},
                               {QStringLiteral("name"), cfg.strName},
                               {QStringLiteral("access"), commAccessName(nGrantedAccess)},
                               {QStringLiteral("logLevel"), cfg.strLogLevel},
                               {QStringLiteral("params"), objTidyParams}});   // 20261020 ZJH 插件 start / validate 收的那一份
}

// ===========================================================================
// 动作
// ===========================================================================
QString commActionName(vision::LineCommand eCmd) {
    // 20261031 ZJH 在动作表里按命令找名字
    for (const ActionRow& r : kActions) {
        if (r.eCmd == eCmd) return QString::fromLatin1(r.szName);   // 20261020 ZJH 找到
    }
    return QString();   // 20261020 ZJH 不是插件能发的命令
}

// 20261031 ZJH 解析插件发来的动作：认动作名，核配方号、测量号、零件号与插件自己的号
bool parseCommAction(const QByteArray& json, CommAction* pOut, QString* pWhy) {
    if (!pOut) return false;   // 20261020 ZJH 没给出参
    *pOut = CommAction{};      // 20261020 ZJH 先清
    QJsonParseError je;        // 20261020 ZJH 解析错误
    const QJsonDocument doc = QJsonDocument::fromJson(json, &je);  // 20261031 ZJH 解析
    // 20261020 ZJH 读不出 / 不是对象：拒
    if (je.error != QJsonParseError::NoError || !doc.isObject()) return fail(pWhy, QStringLiteral("动作不是 JSON 对象：%1").arg(je.errorString()));   // i18n: skip（给插件）
    const QJsonObject o = doc.object();   // 20261020 ZJH 动作
    pOut->strAction = o.value(QStringLiteral("action")).toString();   // 20261020 ZJH 动作名
    // 20261020 ZJH 查表认动作名（区分大小写：与 SDK 文档一字不差）
    for (const ActionRow& r : kActions) {
        if (pOut->strAction == QLatin1String(r.szName)) pOut->eCmd = r.eCmd;  // 20261031 ZJH 名字对上就记下命令
    }
    if (pOut->eCmd == vision::LineCommand::None) return fail(pWhy, QStringLiteral("认不出的动作「%1」").arg(pOut->strAction));   // i18n: skip（给插件）
    // 20261020 ZJH 配方号：带了就要是 qint32 范围内的整数
    const QJsonValue vRec = o.value(QStringLiteral("recipeId"));
    if (!vRec.isUndefined() && !vRec.isNull()) {  // 20261031 ZJH 带了且不为 null 才核
        double d = 0.0;   // 20261020 ZJH 写的号
        const bool bInt = integralOf(vRec, &d) && d >= static_cast<double>(std::numeric_limits<qint32>::min()) &&  // 20261031 ZJH 整数且在 qint32 范围内
                          d <= static_cast<double>(std::numeric_limits<qint32>::max());   // 20261020 ZJH 整数、在范围里
        if (!bInt) return fail(pWhy, QStringLiteral("recipeId 要是整数"));   // i18n: skip（给插件）
        pOut->bRecipeIdInUse = true;                  // 20261020 ZJH 带了
        pOut->nRecipeId = static_cast<qint32>(d);     // 20261020 ZJH 号
    }
    // 20261020 ZJH 准备配方没带配方号：拒（不去猜「当前那个」）
    if (pOut->eCmd == vision::LineCommand::PrepareRecipe && !pOut->bRecipeIdInUse) return fail(pWhy, QStringLiteral("PrepareRecipe 要带 recipeId"));   // i18n: skip（给插件）
    if (!idField(o, "measId", &pOut->strMeasId, pWhy)) return false;   // 20261020 ZJH 测量号
    if (!idField(o, "partId", &pOut->strPartId, pWhy)) return false;   // 20261020 ZJH 零件号
    const QJsonValue vUser = o.value(QStringLiteral("userId"));        // 20261020 ZJH 插件自己的号
    pOut->userId = vUser.isUndefined() ? QJsonValue(QJsonValue::Null) : vUser;   // 20261020 ZJH 没带 = null（ActionDone 照样有这个键）
    return true;   // 20261020 ZJH 读成了
}

// ===========================================================================
// 事件与快照
// ===========================================================================
QString commStateName(vision::LineState eState) {
    // 20261031 ZJH 产线状态转成插件看的英文名
    switch (eState) {
        case vision::LineState::Preoperational:  return QStringLiteral("Preoperational");  // 20261031 ZJH 启动中：开机装配途中或复位途中
        case vision::LineState::Initialized:     return QStringLiteral("Initialized");     // 20261031 ZJH 未装配：没有可运行的工位
        case vision::LineState::Ready:           return QStringLiteral("Ready");           // 20261031 ZJH 就绪
        case vision::LineState::SingleExecution: return QStringLiteral("SingleExecution");       // 20261031 ZJH 单次运行中
        case vision::LineState::Running:         return QStringLiteral("ContinuousExecution");   // 20261020 ZJH 照 MERLIC 的名字
        case vision::LineState::Error:           return QStringLiteral("Error");                 // 20261031 ZJH 出错
        case vision::LineState::Halted:          return QStringLiteral("Halted");                // 20261031 ZJH 停机：资源已释放，等复位
    }
    return QStringLiteral("Error");   // 20261020 ZJH 兜底
}

// 20261031 ZJH 命令来源转成插件看的英文名
QString commSourceName(vision::LineSource eSource) {
    switch (eSource) {  // 20261031 ZJH 按来源分
        case vision::LineSource::Ui:         return QStringLiteral("Ui");  // 20261031 ZJH 界面
        case vision::LineSource::Plc:        return QStringLiteral("Plc");  // 20261031 ZJH PLC 控制块
        case vision::LineSource::Io:         return QStringLiteral("Io");   // 20261031 ZJH IO 控制线
        case vision::LineSource::Boot:       return QStringLiteral("Boot");  // 20261031 ZJH 开机
        case vision::LineSource::Recipe:     return QStringLiteral("Recipe");  // 20261031 ZJH 换型
        case vision::LineSource::Reassemble: return QStringLiteral("Reassemble");  // 20261031 ZJH 重装
        case vision::LineSource::Link:       return QStringLiteral("Link");        // 20261031 ZJH 主从链路
        case vision::LineSource::Plugin:     return QStringLiteral("Plugin");      // 20261031 ZJH 通讯插件
    }
    return QStringLiteral("Ui");   // 20261020 ZJH 兜底
}

// 20261031 ZJH 状态变化事件：从哪个状态到哪个状态，带状态码、忙与接管
QByteArray commEventStateChanged(vision::LineState eFrom, vision::LineState eTo, int nStateCode, bool bBusy, bool bTakenOver) {
    // 20261031 ZJH 紧凑 JSON
    return compact(QJsonObject{{QStringLiteral("from"), commStateName(eFrom)},
                               {QStringLiteral("to"), commStateName(eTo)},
                               {QStringLiteral("stateCode"), nStateCode},
                               {QStringLiteral("busy"), bBusy},
                               {QStringLiteral("takenOver"), bTakenOver}});
}

// 20261031 ZJH 没有字段的事件
QByteArray commEventEmpty() {
    return QByteArrayLiteral("{}");   // 20261020 ZJH 没有字段
}

// 20261031 ZJH 就绪事件：带刚结束的作业号
QByteArray commEventReady(quint32 nEndedJobId) {
    return compact(QJsonObject{{QStringLiteral("jobId"), static_cast<qint64>(nEndedJobId)}});   // 20261020 ZJH 刚结束的作业（0 = 没有）
}

// 20261031 ZJH 配方事件：带配方号
QByteArray commEventRecipe(qint32 nRecipeNo) {
    return compact(QJsonObject{{QStringLiteral("recipeNo"), nRecipeNo}});  // 20261031 ZJH 紧凑 JSON
}

// 20261031 ZJH 作业开始事件：作业号、配方号、是不是连续、测量号与零件号
QByteArray commEventJobStarted(quint32 nJobId, qint32 nRecipeNo, bool bContinuous, const QString& strMeasId, const QString& strPartId) {
    return compact(QJsonObject{{QStringLiteral("jobId"), static_cast<qint64>(nJobId)},  // 20261031 ZJH 紧凑 JSON
                               {QStringLiteral("recipeNo"), nRecipeNo},
                               {QStringLiteral("continuous"), bContinuous},
                               {QStringLiteral("measId"), strMeasId},
                               {QStringLiteral("partId"), strPartId}});
}

// 20261031 ZJH 出错事件：错误码、原因与来源
QByteArray commEventError(quint32 nCode, const QString& strWhy, const QString& strSource) {
    return compact(QJsonObject{{QStringLiteral("code"), static_cast<qint64>(nCode)},  // 20261031 ZJH 紧凑 JSON
                               {QStringLiteral("why"), strWhy},
                               {QStringLiteral("source"), strSource}});
}

// 20261031 ZJH 动作完成事件：动作号、作业号、插件自己的号、动作名、成败、错误码与原因
QByteArray commEventActionDone(quint32 nActionId, const QJsonValue& userId, const QString& strAction, bool bOk, quint32 nCode, const QString& strWhy, quint32 nJobId) {
    return compact(QJsonObject{{QStringLiteral("actionId"), static_cast<qint64>(nActionId)},  // 20261031 ZJH 紧凑 JSON，没带插件自己的号写 null
                               {QStringLiteral("jobId"), static_cast<qint64>(nJobId)},
                               {QStringLiteral("userId"), userId.isUndefined() ? QJsonValue(QJsonValue::Null) : userId},
                               {QStringLiteral("action"), strAction},
                               {QStringLiteral("ok"), bOk},
                               {QStringLiteral("code"), static_cast<qint64>(nCode)},
                               {QStringLiteral("why"), strWhy}});
}

// 20261031 ZJH 一条结果记录转成插件看的 JSON：各值、计时与元数据
QJsonObject commResultJson(const vision::LineResultRecord& rec) {
    QJsonArray arrValues;   // 20261020 ZJH 值
    // 20261020 ZJH 按结果区清单的顺序逐项写
    for (const vision::ExposedValue& v : rec.vecValues) {
        const bool bValid = (v.nFlags & vision::exposeflag::kValid) != 0;   // 20261020 ZJH 有效
        QJsonObject o{{QStringLiteral("name"), v.strName},                  // 20261031 ZJH 名字、类型、位号、有效与否、值
                      {QStringLiteral("type"), vision::exposeTypeName(v.eType)},
                      {QStringLiteral("slot"), v.nSlot},
                      {QStringLiteral("valid"), bValid},
                      {QStringLiteral("value"), bValid ? valueJson(v.value) : QJsonValue(QJsonValue::Null)}};   // 20261020 ZJH 无效写 null
        // 20261020 ZJH 多值：这一轮写了多个值时带上（同界面表格 / 函数图那一份）
        if (bValid && !v.lstValues.isEmpty()) {
            QJsonArray arrMulti;   // 20261020 ZJH 多个值
            for (const QVariant& m : v.lstValues) arrMulti.append(valueJson(m));  // 20261031 ZJH 逐个值转成 JSON
            o.insert(QStringLiteral("values"), arrMulti);  // 20261031 ZJH 多个值放进 values 键
        }
        arrValues.append(o);   // 20261020 ZJH 收下
    }
    // 20261020 ZJH Q15f-P1（设计 R1）：每件计时——{execStart, execEnd, acqMs, procMs}，没有 = null（ABI 只加字段）
    QJsonValue timing(QJsonValue::Null);   // 20261020 ZJH 缺省没有
    if (rec.timing.bValid) {   // 20261020 ZJH 有：起止写 ISO（同 timestamp），两个耗时写毫秒数
        // 20261020 ZJH 评审 A-M3：耗时按整数微秒存，这里才除 1000——一次除法的结果按最短写法输出是干净的（90.3，不是 90.30000000000001）
        timing = QJsonObject{{QStringLiteral("execStart"), isoOf(rec.timing.nStartMs)},
                             {QStringLiteral("execEnd"), isoOf(rec.timing.nEndMs)},
                             {QStringLiteral("acqMs"), static_cast<double>(rec.timing.nAcqUs) / 1000.0},
                             {QStringLiteral("procMs"), static_cast<double>(rec.timing.nProcUs) / 1000.0}};
    }
    // 20261031 ZJH 结果号、作业号、配方号、状态、判定、工位、时间戳等
    return QJsonObject{{QStringLiteral("resultId"), static_cast<qint64>(rec.nResultId)},
                       {QStringLiteral("jobId"), static_cast<qint64>(rec.nJobId)},
                       {QStringLiteral("recipeNo"), rec.nRecipeNo},
                       {QStringLiteral("state"), resultStateName(rec.eState)},
                       {QStringLiteral("judge"), judgeName(rec.nJudge)},
                       {QStringLiteral("station"), rec.strStation},
                       {QStringLiteral("timestamp"), isoOf(rec.nWallMs)},
                       {QStringLiteral("jobStart"), isoOf(rec.nJobStartMs)},
                       {QStringLiteral("measId"), rec.strMeasId},
                       {QStringLiteral("partId"), rec.strPartId},
                       {QStringLiteral("timing"), timing},   // 20261020 ZJH Q15f-P1
                       {QStringLiteral("values"), arrValues}};
}

// 20261031 ZJH 结果事件：一条结果记录
QByteArray commEventResult(const vision::LineResultRecord& rec) {
    return compact(commResultJson(rec));   // 20261020 ZJH 紧凑写法
}

// 20261031 ZJH 给事件 JSON 前面插上之前丢了几个事件
QByteArray commWithDropped(const QByteArray& json, quint32 nDropped) {
    if (nDropped == 0 || !json.startsWith('{')) return json;   // 20261020 ZJH 没丢 / 不是对象：原样
    const QByteArray strDropped = QByteArrayLiteral("{\"dropped\":") + QByteArray::number(nDropped);   // 20261020 ZJH 前缀
    if (json.trimmed() == QByteArrayLiteral("{}")) return strDropped + '}';   // 20261020 ZJH 空对象
    return strDropped + ',' + json.mid(1);   // 20261020 ZJH 插在最前面（键序不影响读）
}

// 20261031 ZJH 状态快照：状态、中文名、状态码、忙、接管、远程控制、配方号、作业号、最近结果号
QByteArray commStatusJson(const CommStatusSnapshot& snap) {
    return compact(QJsonObject{{QStringLiteral("state"), commStateName(snap.eState)},  // 20261031 ZJH 紧凑 JSON
                               {QStringLiteral("stateName"), vision::lineStateName(snap.eState)},
                               {QStringLiteral("stateCode"), snap.nStateCode},
                               {QStringLiteral("busy"), snap.bBusy},
                               {QStringLiteral("takenOver"), snap.bTakenOver},
                               {QStringLiteral("remote"), snap.bRemote},
                               {QStringLiteral("recipeNo"), snap.nRecipeNo},
                               {QStringLiteral("jobId"), static_cast<qint64>(snap.nJobId)},
                               {QStringLiteral("lastResultId"), static_cast<qint64>(snap.nLastResultId)}});
}

// 20261031 ZJH 配方表转成 JSON 数组：号、名字、准备好没有
QByteArray commRecipesJson(const QVector<CommRecipeEntry>& vec) {
    QJsonArray arr;   // 20261020 ZJH 配方表
    for (const CommRecipeEntry& e : vec) {                      // 20261031 ZJH 逐份配方
        arr.append(QJsonObject{{QStringLiteral("recipeNo"), e.nRecipeNo}, {QStringLiteral("name"), e.strName}, {QStringLiteral("prepared"), e.bPrepared}});  // 20261031 ZJH 号、名字、准备好没有
    }
    return QJsonDocument(arr).toJson(QJsonDocument::Compact);   // 20261020 ZJH 紧凑写法
}

// 20261020 ZJH Q15g-P1：结果区清单 → [{name, type, slot}]
QByteArray commLayoutJson(const QVector<vision::ExposeItem>& vecLayout) {
    QJsonArray arr;   // 20261020 ZJH 清单
    for (const vision::ExposeItem& it : vecLayout) {   // 20261020 ZJH 按次序逐项（= 结果 values 的次序）
        arr.append(QJsonObject{{QStringLiteral("name"), it.strName},  // 20261031 ZJH 名字、类型、位号
                               {QStringLiteral("type"), vision::exposeTypeName(it.eType)},
                               {QStringLiteral("slot"), it.nSlot}});
    }
    return QJsonDocument(arr).toJson(QJsonDocument::Compact);   // 20261020 ZJH 紧凑写法
}

// ===========================================================================
// 事件队列
// ===========================================================================
CommEventQueue::CommEventQueue(int nCapacity) : m_nCap(std::max(1, nCapacity)) {}   // 20261020 ZJH 容量至少 1

// 20261031 ZJH 推一个事件进队列，满了丢最旧
void CommEventQueue::push(int nType, const QByteArray& json) {
    {
        QMutexLocker locker(&m_mutex);   // 20261020 ZJH 与 wait 互斥
        // 20261020 ZJH 满了：丢最旧（插件太慢，产线不等它）
        if (static_cast<int>(m_items.size()) >= m_nCap) {
            m_items.pop_front();   // 20261031 ZJH 丢最旧的一个
            ++m_nDroppedPending;   // 20261020 ZJH 下一个取出的事件上告诉插件
            ++m_nDroppedTotal;     // 20261020 ZJH 累计
        }
        m_items.push_back(Item{nType, json});   // 20261020 ZJH 排到最后
    }
    m_cond.wakeOne();   // 20261020 ZJH 叫醒等着的插件线程
}

// 20261031 ZJH 插件线程上取一个事件，最多等 nTimeoutMs，取到返回真
bool CommEventQueue::wait(int nTimeoutMs, int* pType, QByteArray* pJson) {
    QMutexLocker locker(&m_mutex);   // 20261020 ZJH 与 push 互斥
    // 20261020 ZJH 期限（< 0 = 一直等）
    QDeadlineTimer deadline = nTimeoutMs < 0 ? QDeadlineTimer(QDeadlineTimer::Forever) : QDeadlineTimer(nTimeoutMs);
    // 20261020 ZJH 空着就等（防假唤醒：醒了再看一次）；关了不等
    while (m_items.empty() && !m_bClosed) {
        if (!m_cond.wait(&m_mutex, deadline)) break;   // 20261020 ZJH 到期了
    }
    if (m_items.empty()) return false;   // 20261020 ZJH 超时
    Item it = std::move(m_items.front());   // 20261020 ZJH 取最前面的
    m_items.pop_front();                    // 20261031 ZJH 移出队列
    if (pType) *pType = it.nType;                                        // 20261020 ZJH 类型
    if (pJson) *pJson = commWithDropped(it.json, m_nDroppedPending);     // 20261020 ZJH 带上这之前丢的个数
    m_nDroppedPending = 0;   // 20261020 ZJH 告诉过了
    return true;             // 20261020 ZJH 取到了
}

// 20261031 ZJH 在排的事件个数
int CommEventQueue::size() const {
    QMutexLocker locker(&m_mutex);              // 20261020 ZJH 读要锁
    return static_cast<int>(m_items.size());    // 20261020 ZJH 在排的个数
}

// 20261031 ZJH 累计丢掉的事件个数
quint64 CommEventQueue::droppedTotal() const {
    QMutexLocker locker(&m_mutex);   // 20261020 ZJH 读要锁
    return m_nDroppedTotal;          // 20261020 ZJH 累计
}

// 20261031 ZJH 关队列：叫醒等着的插件线程
void CommEventQueue::close() {
    {
        QMutexLocker locker(&m_mutex);   // 20261020 ZJH 写要锁
        m_bClosed = true;                // 20261020 ZJH 关了
    }
    m_cond.wakeAll();   // 20261020 ZJH 叫醒在等的（取完排着的就返回）
}

// 20261031 ZJH 关了没有
bool CommEventQueue::closed() const {
    QMutexLocker locker(&m_mutex);   // 20261020 ZJH 读要锁
    return m_bClosed;                // 20261031 ZJH 交回关没关
}

// ===========================================================================
// 结果仓库
// ===========================================================================
CommResultStore::CommResultStore(int nCapacity) : m_nCap(std::max(1, nCapacity)) {}   // 20261020 ZJH 容量至少 1

// 20261031 ZJH 收下一条结果，超过容量丢最旧
void CommResultStore::add(quint32 nResultId, const QByteArray& json) {
    QMutexLocker locker(&m_mutex);              // 20261020 ZJH 与读互斥
    m_items.push_back(Item{nResultId, json});   // 20261020 ZJH 新的放最后
    while (static_cast<int>(m_items.size()) > m_nCap) m_items.pop_front();   // 20261020 ZJH 超了丢最旧
}

// 20261031 ZJH 按结果号取一条结果，0 = 最近一条
QByteArray CommResultStore::get(quint32 nResultId) const {
    QMutexLocker locker(&m_mutex);   // 20261020 ZJH 读要锁
    if (m_items.empty()) return QByteArray();               // 20261020 ZJH 一条都没有
    if (nResultId == 0) return m_items.back().json;         // 20261020 ZJH 0 = 最近一条
    // 20261020 ZJH 从新往旧找
    for (auto it = m_items.rbegin(); it != m_items.rend(); ++it) {
        if (it->nResultId == nResultId) return it->json;    // 20261020 ZJH 找到
    }
    return QByteArray();   // 20261020 ZJH 不在仓库里（太旧或没有）
}

// 20261031 ZJH 取最近 nMax 条结果拼成 JSON 数组，旧的在前
QByteArray CommResultStore::latest(int nMax) const {
    QMutexLocker locker(&m_mutex);   // 20261020 ZJH 读要锁
    const int nSize = static_cast<int>(m_items.size());           // 20261020 ZJH 留着几条
    const int nTake = std::clamp(nMax, 0, nSize);                 // 20261020 ZJH 取几条
    QByteArray out = QByteArrayLiteral("[");                      // 20261020 ZJH 拼数组（每条已是紧凑 JSON，不再解析一遍）
    for (int i = nSize - nTake; i < nSize; ++i) {                 // 20261031 ZJH 从倒数第 nTake 条到最后
        if (i > nSize - nTake) out += ',';   // 20261020 ZJH 分隔
        out += m_items[static_cast<size_t>(i)].json;              // 20261031 ZJH 接上这一条
    }
    out += ']';   // 20261031 ZJH 收尾
    return out;   // 20261020 ZJH 旧的在前
}

// 20261031 ZJH 留着的结果条数
int CommResultStore::size() const {
    QMutexLocker locker(&m_mutex);              // 20261020 ZJH 读要锁
    return static_cast<int>(m_items.size());    // 20261020 ZJH 留着几条
}

}   // namespace quartz::app
