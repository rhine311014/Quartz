// 20261020 ZJH Q15b-P1 通讯页的纯模型（见头文件；设计 docs/superpowers/specs/2026-10-20-quartz-q15b-comm-page-design.md §2）
#include "CommPageModel.h"

#include <QCoreApplication>   // 20261020 ZJH translate（界面文字）
#include <QSet>               // 20261020 ZJH 改动摘要里的键集合

#include <algorithm>   // 20261020 ZJH std::max / std::stable_sort
#include <cmath>       // 20261020 ZJH std::floor / std::isfinite / std::llround

namespace quartz::ui {

namespace {   // 20261020 ZJH 本文件私有

// 20261020 ZJH 一个 JSON 值的原样文字（审计 / 悬停用：字符串原样、数字照写、布尔 true / false、null 空）
QString jsonText(const QJsonValue& v) {
    if (v.isString()) return v.toString();                                        // 20261020 ZJH 字符串
    if (v.isBool()) return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");   // 20261020 ZJH 布尔
    if (v.isDouble()) {
        const double d = v.toDouble();                                            // 20261020 ZJH 数
        if (std::isfinite(d) && std::floor(d) == d && std::abs(d) < 1e15) return QString::number(static_cast<qint64>(d));   // 20261020 ZJH 整数不带小数点
        return QString::number(d, 'g', 12);                                       // 20261020 ZJH 实数
    }
    return QString();   // 20261020 ZJH 缺 / null
}

// 20261020 ZJH 声明里有没有这个键
bool vecSpecsHas(const QVector<CommUiParamSpec>& vecSpecs, const QString& strKey) {
    for (const CommUiParamSpec& s : vecSpecs) {
        if (s.strKey == strKey) return true;
    }
    return false;
}

// 20261020 ZJH 级别的严重程度（排序用）
int levelRank(const QString& s) {
    if (s == QStringLiteral("error")) return 2;     // 20261020 ZJH 最严重
    if (s == QStringLiteral("warning")) return 1;   // 20261020 ZJH 其次
    return 0;                                        // 20261020 ZJH info
}

}   // namespace

bool CommUiValidation::hasError() const {
    for (const CommUiMessage& m : vecMessages) {
        if (m.strLevel == QStringLiteral("error")) return true;   // 20261020 ZJH 整体有错
    }
    for (auto it = mapFields.constBegin(); it != mapFields.constEnd(); ++it) {
        if (it.value() == QStringLiteral("error")) return true;   // 20261020 ZJH 单项有错
    }
    return false;   // 20261020 ZJH 没有错
}

// ===========================================================================
// 状态
// ===========================================================================
CommStatusView commStatusOf(const CommUiInstance& inst) {
    CommStatusView v;   // 20261020 ZJH 结论
    const QString strBoot = inst.bEnabled ? QCoreApplication::translate("quartz::ui::CommPage", "开机启动") : QCoreApplication::translate("quartz::ui::CommPage", "开机不起");   // 20261020 ZJH 开机起不起（悬停里说）
    // 20261020 ZJH 插件没加载：红（起不来，配置原样留着）
    if (inst.bPluginMissing) {
        v.eDot = CommDot::Failed;
        v.strText = QCoreApplication::translate("quartz::ui::CommPage", "插件「%1」没加载").arg(inst.strPlugin);
        v.strTip = strBoot;
        return v;
    }
    // 20261020 ZJH 插件异常过：红（重启程序之前不能再起）
    if (inst.bPoisoned) {
        v.eDot = CommDot::Failed;
        v.strText = QCoreApplication::translate("quartz::ui::CommPage", "插件异常过：重启程序之后才能再起");
        v.strTip = inst.strError.isEmpty() ? strBoot : inst.strError + QLatin1Char('\n') + strBoot;
        return v;
    }
    switch (inst.eState) {
        case CommUiState::Running:
            v.eDot = CommDot::Running;   // 20261020 ZJH 绿
            v.strText = QCoreApplication::translate("quartz::ui::CommPage", "运行中");
            v.strTip = QCoreApplication::translate("quartz::ui::CommPage", "事件在排 %1 · 丢弃 %2").arg(inst.nQueued).arg(inst.nDropped) + QLatin1Char('\n') + strBoot;
            return v;
        case CommUiState::Failed:
            v.eDot = CommDot::Failed;    // 20261020 ZJH 红
            v.strText = QCoreApplication::translate("quartz::ui::CommPage", "出错：%1").arg(inst.strError);
            v.strTip = strBoot;
            return v;
        case CommUiState::Stopped:
            break;   // 20261020 ZJH 落到下面
    }
    v.eDot = CommDot::Stopped;   // 20261020 ZJH 灰
    v.strText = QCoreApplication::translate("quartz::ui::CommPage", "停着");
    v.strTip = strBoot;
    return v;
}

// ===========================================================================
// 访问等级与日志级别
// ===========================================================================
QVector<CommAccessChoice> commAccessChoices(quint32 nCapabilities) {
    QVector<CommAccessChoice> vec;   // 20261020 ZJH 选项
    if (nCapabilities & kCommUiMonitor) vec.push_back({kCommUiMonitor, commAccessTitle(kCommUiMonitor)});   // 20261020 ZJH 能监视
    if (nCapabilities & kCommUiControl) vec.push_back({kCommUiControl, commAccessTitle(kCommUiControl)});   // 20261020 ZJH 能控制
    // 20261020 ZJH 两样都能：再多一个两样都要
    if ((nCapabilities & kCommUiMonitor) && (nCapabilities & kCommUiControl)) vec.push_back({kCommUiMonitor | kCommUiControl, commAccessTitle(kCommUiMonitor | kCommUiControl)});
    return vec;
}

QString commAccessTitle(quint32 nAccess) {
    const quint32 n = nAccess & (kCommUiMonitor | kCommUiControl);   // 20261020 ZJH 只看认得的两位
    if (n == (kCommUiMonitor | kCommUiControl)) return QCoreApplication::translate("quartz::ui::CommPage", "监视和控制");   // 20261020 ZJH 两样
    if (n == kCommUiControl) return QCoreApplication::translate("quartz::ui::CommPage", "控制");                             // 20261020 ZJH 只控制
    if (n == kCommUiMonitor) return QCoreApplication::translate("quartz::ui::CommPage", "监视");                             // 20261020 ZJH 只监视
    return QCoreApplication::translate("quartz::ui::CommPage", "无");                                                        // 20261020 ZJH 都没有
}

QString commAccessWarning(quint32 nAccess) {
    if ((nAccess & kCommUiControl) == 0) return QString();   // 20261020 ZJH 不含控制：不提示
    return QCoreApplication::translate("quartz::ui::CommPage", "运行时产线受它控制：界面启停、重装要先接管，开机也不自动运行");   // 20261020 ZJH 取舍 B-f（Q15a T1-s）
}

quint32 commDefaultAccess(quint32 nCapabilities) {
    if (nCapabilities & kCommUiMonitor) return kCommUiMonitor;   // 20261020 ZJH 能监视：缺省只监视（不让产线变成受控）
    if (nCapabilities & kCommUiControl) return kCommUiControl;   // 20261020 ZJH 只会控制
    return kCommUiMonitor;                                       // 20261020 ZJH 插件什么都没报：按监视（起的时候宿主会说给不了）
}

QStringList commLogLevelKeys() {
    return {QStringLiteral("debug"), QStringLiteral("info"), QStringLiteral("warning"), QStringLiteral("error")};   // 20261020 ZJH 同宿主
}

QString commLogLevelTitle(const QString& strKey) {
    if (strKey == QStringLiteral("debug")) return QCoreApplication::translate("quartz::ui::CommPage", "调试");     // 20261020 ZJH 调试
    if (strKey == QStringLiteral("warning")) return QCoreApplication::translate("quartz::ui::CommPage", "警告");   // 20261020 ZJH 警告
    if (strKey == QStringLiteral("error")) return QCoreApplication::translate("quartz::ui::CommPage", "错误");     // 20261020 ZJH 错误
    return QCoreApplication::translate("quartz::ui::CommPage", "信息");                                            // 20261020 ZJH info 及认不出的
}

// ===========================================================================
// 参数
// ===========================================================================
QVector<CommParamGroup> commGroupSpecs(const QVector<CommUiParamSpec>& vecSpecs) {
    QVector<CommParamGroup> vec;   // 20261020 ZJH 分组
    for (int i = 0; i < vecSpecs.size(); ++i) {
        const QString strTitle = vecSpecs[i].strCategory.trimmed().isEmpty() ? QCoreApplication::translate("quartz::ui::CommPage", "常规") : vecSpecs[i].strCategory.trimmed();   // 20261020 ZJH 空类别 = 常规
        // 20261020 ZJH 找已有的组（声明里类别可能不挨着）
        int nGroup = -1;
        for (int g = 0; g < vec.size(); ++g) {
            if (vec[g].strTitle == strTitle) { nGroup = g; break; }
        }
        if (nGroup < 0) {
            vec.push_back(CommParamGroup{strTitle, {}});   // 20261020 ZJH 新组排在后面（第一次出现的次序）
            nGroup = static_cast<int>(vec.size()) - 1;
        }
        vec[nGroup].vecIndex.push_back(i);   // 20261020 ZJH 归进这一组
    }
    return vec;
}

int commEnumIndexOf(const CommUiParamSpec& spec, const QJsonValue& v) {
    for (int i = 0; i < spec.vecItems.size(); ++i) {
        if (spec.vecItems[i].value == v) return i;   // 20261020 ZJH QJsonValue 的数字按 double 比：1 与 1.0 相同
    }
    return -1;   // 20261020 ZJH 不在选项里
}

QJsonValue commJsonFromEditor(const CommUiParamSpec& spec, const QVariant& vEditor) {
    switch (spec.eType) {
        case CommUiParamType::Int: {
            bool bOk = false;                                  // 20261020 ZJH 转得成不成
            const qlonglong n = vEditor.toLongLong(&bOk);      // 20261020 ZJH 数值框交的整数
            return bOk ? QJsonValue(static_cast<qint64>(n)) : spec.defVal;
        }
        case CommUiParamType::Real: {
            bool bOk = false;
            const double d = vEditor.toDouble(&bOk);           // 20261020 ZJH 数值框交的实数
            return (bOk && std::isfinite(d)) ? QJsonValue(d) : spec.defVal;
        }
        case CommUiParamType::Bool:
            return vEditor.isValid() ? QJsonValue(vEditor.toBool()) : spec.defVal;   // 20261020 ZJH 勾选框
        case CommUiParamType::Text:
        case CommUiParamType::Password:
            return vEditor.isValid() ? QJsonValue(vEditor.toString()) : spec.defVal;   // 20261020 ZJH 文本框
        case CommUiParamType::Enum: {
            bool bOk = false;
            const int nIndex = vEditor.toInt(&bOk);            // 20261020 ZJH 下拉的下标
            if (!bOk || nIndex < 0 || nIndex >= spec.vecItems.size()) return spec.defVal;   // 20261020 ZJH 越界：缺省
            return spec.vecItems[nIndex].value;                // 20261020 ZJH 选项的值
        }
    }
    return spec.defVal;   // 20261020 ZJH 兜底
}

QVariant commEditorFromJson(const CommUiParamSpec& spec, const QJsonValue& vIn) {
    const QJsonValue v = vIn.isUndefined() || vIn.isNull() ? spec.defVal : vIn;   // 20261020 ZJH 缺：缺省
    switch (spec.eType) {
        case CommUiParamType::Int:
            return static_cast<qlonglong>(v.isDouble() ? std::llround(v.toDouble()) : std::llround(spec.defVal.toDouble()));   // 20261020 ZJH 整数
        case CommUiParamType::Real:
            return v.isDouble() ? v.toDouble() : spec.defVal.toDouble();   // 20261020 ZJH 实数
        case CommUiParamType::Bool:
            return v.isBool() ? v.toBool() : spec.defVal.toBool();         // 20261020 ZJH 布尔
        case CommUiParamType::Text:
        case CommUiParamType::Password:
            return v.isString() ? v.toString() : spec.defVal.toString();   // 20261020 ZJH 文字
        case CommUiParamType::Enum: {
            const int nIndex = commEnumIndexOf(spec, v);                   // 20261020 ZJH 下标
            return nIndex >= 0 ? nIndex : std::max(0, commEnumIndexOf(spec, spec.defVal));   // 20261020 ZJH 不在选项里：缺省的下标
        }
    }
    return QVariant();   // 20261020 ZJH 兜底
}

QString commParamTooltip(const CommUiParamSpec& spec) {
    QStringList lstFacts;   // 20261020 ZJH 事实：键名 · 范围 · 缺省
    lstFacts << spec.strKey;
    if (spec.bHasMin || spec.bHasMax) {
        const QString strMin = spec.bHasMin ? jsonText(QJsonValue(spec.dMin)) : QStringLiteral("…");   // 20261020 ZJH 下限
        const QString strMax = spec.bHasMax ? jsonText(QJsonValue(spec.dMax)) : QStringLiteral("…");   // 20261020 ZJH 上限
        lstFacts << QStringLiteral("%1 – %2%3").arg(strMin, strMax, spec.strSuffix);
    }
    // 20261020 ZJH 缺省（密码不显示）
    if (spec.eType != CommUiParamType::Password) lstFacts << QCoreApplication::translate("quartz::ui::CommPage", "缺省 %1").arg(jsonText(spec.defVal));
    const QString strFacts = lstFacts.join(QStringLiteral(" · "));
    return spec.strHint.isEmpty() ? strFacts : spec.strHint + QLatin1Char('\n') + strFacts;   // 20261020 ZJH 有说明放前面
}

// ===========================================================================
// 校验
// ===========================================================================
QString commFieldLevel(const CommUiValidation& v, const QString& strKey) {
    if (v.lstDisabled.contains(strKey)) return QString();   // 20261020 ZJH 压灰的不着色
    return v.mapFields.value(strKey);                       // 20261020 ZJH 单项级别（没有 = 空）
}

CommBanner commBannerOf(const CommUiValidation& v, const QString& strApplyError) {
    struct Line {
        int     nRank;   // 20261020 ZJH 严重程度
        QString strText; // 20261020 ZJH 一行
    };
    QVector<Line> vec;   // 20261020 ZJH 全部行
    if (!strApplyError.isEmpty()) vec.push_back({3, strApplyError});   // 20261020 ZJH 写回被拒：放第一行
    bool bAnyErrorMessage = false;   // 20261020 ZJH 有没有整体 error 消息
    for (const CommUiMessage& m : v.vecMessages) {
        vec.push_back({levelRank(m.strLevel), m.strText});
        bAnyErrorMessage = bAnyErrorMessage || m.strLevel == QStringLiteral("error");
    }
    // 20261020 ZJH 单项 error 而没有整体 error 消息：补一句点名哪一项（不然消息条是空的、只看得到红框）
    if (!bAnyErrorMessage) {
        QStringList lstKeys;   // 20261020 ZJH 报错的项
        for (auto it = v.mapFields.constBegin(); it != v.mapFields.constEnd(); ++it) {
            if (it.value() == QStringLiteral("error") && !v.lstDisabled.contains(it.key())) lstKeys << it.key();
        }
        lstKeys.sort();
        for (const QString& k : lstKeys) vec.push_back({2, QCoreApplication::translate("quartz::ui::CommPage", "参数「%1」不合").arg(k)});
    }
    for (const QString& w : v.lstTidyWarnings) vec.push_back({1, w});   // 20261020 ZJH 宿主的收拾提醒：算 warning
    if (vec.isEmpty()) return CommBanner{};   // 20261020 ZJH 没有：不显示
    std::stable_sort(vec.begin(), vec.end(), [](const Line& a, const Line& b) { return a.nRank > b.nRank; });   // 20261020 ZJH 严重的在前
    QStringList lst;   // 20261020 ZJH 文字
    for (const Line& l : vec) lst << l.strText;
    const int nTop = vec.first().nRank;   // 20261020 ZJH 最严重的
    return CommBanner{nTop >= 2 ? QStringLiteral("error") : (nTop == 1 ? QStringLiteral("warning") : QStringLiteral("info")), lst.join(QLatin1Char('\n'))};
}

// ===========================================================================
// 能不能
// ===========================================================================
CommAbility commAbilityOf(const CommUiInstance& inst, bool bHasPerm) {
    CommAbility a;   // 20261020 ZJH 结论
    // 20261020 ZJH 没有「通讯设置」：只读
    if (!bHasPerm) {
        a.strWhyNot = QCoreApplication::translate("quartz::ui::CommPage", "只读：要「通讯设置」权限");
        return a;
    }
    a.bRemove = true;                                    // 20261020 ZJH 删总能删（运行中的先停）
    // 20261020 ZJH 在跑能停；没在跑但记着开机启动的（起不来、插件异常过、插件没加载）也能按：清掉开机启动（Q15b 评审 A-I4 / B-I1）
    a.bStop = inst.eState == CommUiState::Running || inst.bEnabled;
    a.bEdit = !inst.bPluginMissing;                      // 20261020 ZJH 插件没加载：不知道参数怎么声明，不能改
    a.bStart = inst.eState != CommUiState::Running && !inst.bPluginMissing && !inst.bPoisoned;   // 20261020 ZJH 拉黑的不能起
    if (inst.bPluginMissing) a.strWhyNot = QCoreApplication::translate("quartz::ui::CommPage", "插件「%1」没加载：只能删除").arg(inst.strPlugin);
    else if (inst.bPoisoned) a.strWhyNot = QCoreApplication::translate("quartz::ui::CommPage", "插件异常过：重启程序之后才能再起（改的配置照样存）");
    return a;
}

// ===========================================================================
// 审计用的改动摘要（中文原文）
// ===========================================================================
QString commParamsDiff(const QVector<CommUiParamSpec>& vecSpecs, const QJsonObject& objOld, const QJsonObject& objNew) {
    QStringList lstKeys;    // 20261020 ZJH 按声明顺序，再接没声明的（按名字）
    QSet<QString> setSeen;  // 20261020 ZJH 已排进去的
    QSet<QString> setPwd;   // 20261020 ZJH 密码类的键
    for (const CommUiParamSpec& s : vecSpecs) {
        lstKeys << s.strKey;
        setSeen.insert(s.strKey);
        if (s.eType == CommUiParamType::Password) setPwd.insert(s.strKey);
    }
    QStringList lstExtra;   // 20261020 ZJH 没声明的键
    for (const QString& k : objOld.keys() + objNew.keys()) {
        if (!setSeen.contains(k)) { setSeen.insert(k); lstExtra << k; }
    }
    lstExtra.sort();
    lstKeys << lstExtra;
    QStringList lst;   // 20261020 ZJH 改了的
    for (const QString& k : lstKeys) {
        const QJsonValue vOld = objOld.value(k);   // 20261020 ZJH 旧
        const QJsonValue vNew = objNew.value(k);   // 20261020 ZJH 新
        if (vOld == vNew) continue;                // 20261020 ZJH 没改
        // 20261020 ZJH 密码：只说改了（取舍 B-h）；插件没声明的键不知道是不是密码，也只说改了（Q15b 评审 A-I3）
        if (setPwd.contains(k)) lst << QStringLiteral("%1：**** → ****").arg(k);   // i18n: skip（审计）
        else if (!vecSpecsHas(vecSpecs, k)) lst << QStringLiteral("%1：（已改）").arg(k);   // i18n: skip（审计）
        else lst << QStringLiteral("%1：%2 → %3").arg(k, jsonText(vOld), jsonText(vNew));   // i18n: skip（审计）
    }
    return lst.join(QStringLiteral("；"));   // i18n: skip（审计）
}

QString commSettingsDiff(const CommUiInstance& oldInst, const CommUiInstance& newInst) {
    QStringList lst;   // 20261020 ZJH 改了的
    if (oldInst.strName != newInst.strName) lst << QStringLiteral("名称：%1 → %2").arg(oldInst.strName, newInst.strName);   // i18n: skip（审计）
    if (oldInst.nAccess != newInst.nAccess) {
        // 20261020 ZJH 审计写配置里的写法（monitor / control / both），不随界面语言
        auto name = [](quint32 n) {
            const quint32 m = n & (kCommUiMonitor | kCommUiControl);
            if (m == (kCommUiMonitor | kCommUiControl)) return QStringLiteral("both");
            return m == kCommUiControl ? QStringLiteral("control") : QStringLiteral("monitor");
        };
        lst << QStringLiteral("访问等级：%1 → %2").arg(name(oldInst.nAccess), name(newInst.nAccess));   // i18n: skip（审计）
    }
    if (oldInst.strLogLevel != newInst.strLogLevel) lst << QStringLiteral("日志级别：%1 → %2").arg(oldInst.strLogLevel, newInst.strLogLevel);   // i18n: skip（审计）
    return lst.join(QStringLiteral("；"));   // i18n: skip（审计）
}

bool commLooksSecret(const QString& strKey) {
    const QString k = strKey.toLower();   // 20261020 ZJH 不分大小写
    // 20261020 ZJH 常见的写法：password / passwd / pwd / secret / token / apikey
    return k.contains(QStringLiteral("pass")) || k.contains(QStringLiteral("pwd")) || k.contains(QStringLiteral("secret")) || k.contains(QStringLiteral("token")) ||
           k.contains(QStringLiteral("apikey"));
}

// ===========================================================================
// 内置条目
// ===========================================================================
CommStatusView commBuiltinStatus(const CommUiBuiltin& b) {
    CommStatusView v;   // 20261020 ZJH 结论
    v.strTip = b.strConfigPath.isEmpty() ? QString() : QCoreApplication::translate("quartz::ui::CommPage", "配置：%1（改了重启生效）").arg(b.strConfigPath);
    // 20261020 ZJH 没启用：配置坏了 / 起不来是红，不然灰
    if (!b.bEnabled) {
        v.eDot = b.strProblem.isEmpty() ? CommDot::Stopped : CommDot::Failed;
        v.strText = b.strProblem.isEmpty() ? QCoreApplication::translate("quartz::ui::CommPage", "没启用") : QCoreApplication::translate("quartz::ui::CommPage", "没启用成：%1").arg(b.strProblem);
        return v;
    }
    // 20261020 ZJH 启用了：连着绿、断开红
    v.eDot = b.bLinkOk ? CommDot::Running : CommDot::Failed;
    if (b.bLinkOk) v.strText = QCoreApplication::translate("quartz::ui::CommPage", "启用 · 连着");
    // 20261020 ZJH Q15b 评审 B-M9：断开但还没有原因（刚开机、第一拍没回来）：不带冒号
    else if (b.strProblem.isEmpty()) v.strText = QCoreApplication::translate("quartz::ui::CommPage", "启用 · 断开");
    else v.strText = QCoreApplication::translate("quartz::ui::CommPage", "启用 · 断开：%1").arg(b.strProblem);
    return v;
}

}   // namespace quartz::ui
