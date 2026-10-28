// 20261020 ZJH Q15b-P1 通讯页纯模型的用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15b-comm-page-design.md §2）：
// 状态圆点与文字、访问等级选项 / 提示 / 缺省、日志级别、参数分组、编辑器值 ↔ JSON、悬停、单项级别与消息条、能不能改 / 起 / 停 / 删、改动摘要（密码打码）、内置条目
#include <doctest/doctest.h>
#include "CommPageModel.h"   // 被测

#include <string>   // 20261020 ZJH INFO 里的键名

using namespace quartz::ui;   // 20261020 ZJH 被测在界面命名空间

namespace {   // 20261020 ZJH 本文件私有

// 20261020 ZJH 一项参数声明
CommUiParamSpec spec(const char* szKey, CommUiParamType eType, const QJsonValue& def, const char* szCategory = "") {
    CommUiParamSpec s;
    s.strKey = QString::fromLatin1(szKey);
    s.eType = eType;
    s.defVal = def;
    s.strCategory = QString::fromUtf8(szCategory);
    return s;
}

// 20261020 ZJH 一个枚举声明：0 / 1 / 2，缺省 1
CommUiParamSpec qosSpec() {
    CommUiParamSpec s = spec("qos", CommUiParamType::Enum, QJsonValue(1));
    s.vecItems = {{QJsonValue(0), QStringLiteral("at most once")}, {QJsonValue(1), QStringLiteral("at least once")}, {QJsonValue(2), QString()}};
    return s;
}

}   // namespace

TEST_CASE("Q15b-P1 comm page model: status dots and texts cover running, stopped, failed, missing plugin and poisoned") {
    CommUiInstance i;   // 20261020 ZJH 一个实例
    i.strPlugin = QStringLiteral("mqtt");
    CHECK(commStatusOf(i).eDot == CommDot::Stopped);
    CHECK(commStatusOf(i).strText == QStringLiteral("停着"));
    CHECK(commStatusOf(i).strTip.contains(QStringLiteral("开机不起")));
    i.bEnabled = true;
    i.eState = CommUiState::Running;
    i.nQueued = 3;
    i.nDropped = 7;
    CHECK(commStatusOf(i).eDot == CommDot::Running);
    CHECK(commStatusOf(i).strTip.contains(QStringLiteral("在排 3")));
    CHECK(commStatusOf(i).strTip.contains(QStringLiteral("丢弃 7")));
    CHECK(commStatusOf(i).strTip.contains(QStringLiteral("开机启动")));
    i.eState = CommUiState::Failed;
    i.strError = QStringLiteral("连不上");
    CHECK(commStatusOf(i).eDot == CommDot::Failed);
    CHECK(commStatusOf(i).strText.contains(QStringLiteral("连不上")));
    i.bPoisoned = true;
    CHECK(commStatusOf(i).strText.contains(QStringLiteral("重启程序")));
    CHECK(commStatusOf(i).strTip.contains(QStringLiteral("连不上")));
    i.bPluginMissing = true;   // 20261020 ZJH 没加载优先
    CHECK(commStatusOf(i).eDot == CommDot::Failed);
    CHECK(commStatusOf(i).strText.contains(QStringLiteral("mqtt")));
}

TEST_CASE("Q15b-P1 comm page model: access choices follow the plugin's capabilities, control shows a warning, defaults to monitor") {
    const QVector<CommAccessChoice> both = commAccessChoices(kCommUiMonitor | kCommUiControl);
    REQUIRE(both.size() == 3);
    CHECK(both[0].nAccess == kCommUiMonitor);
    CHECK(both[1].nAccess == kCommUiControl);
    CHECK(both[2].nAccess == (kCommUiMonitor | kCommUiControl));
    CHECK(both[2].strTitle == QStringLiteral("监视和控制"));
    const QVector<CommAccessChoice> mon = commAccessChoices(kCommUiMonitor);
    REQUIRE(mon.size() == 1);
    CHECK(mon[0].strTitle == QStringLiteral("监视"));
    REQUIRE(commAccessChoices(kCommUiControl).size() == 1);
    CHECK(commAccessChoices(0).isEmpty());
    CHECK(commAccessWarning(kCommUiMonitor).isEmpty());
    CHECK(commAccessWarning(kCommUiControl).contains(QStringLiteral("接管")));
    CHECK(commAccessWarning(kCommUiMonitor | kCommUiControl).contains(QStringLiteral("开机也不自动运行")));
    CHECK(commDefaultAccess(kCommUiMonitor | kCommUiControl) == kCommUiMonitor);   // 20261020 ZJH 取舍 B-f
    CHECK(commDefaultAccess(kCommUiControl) == kCommUiControl);
    CHECK(commDefaultAccess(0) == kCommUiMonitor);
    CHECK(commAccessTitle(0) == QStringLiteral("无"));
    CHECK(commLogLevelKeys() == QStringList{QStringLiteral("debug"), QStringLiteral("info"), QStringLiteral("warning"), QStringLiteral("error")});
    CHECK(commLogLevelTitle(QStringLiteral("warning")) == QStringLiteral("警告"));
    CHECK(commLogLevelTitle(QStringLiteral("debug")) == QStringLiteral("调试"));
    CHECK(commLogLevelTitle(QStringLiteral("error")) == QStringLiteral("错误"));
    CHECK(commLogLevelTitle(QStringLiteral("odd")) == QStringLiteral("信息"));
}

TEST_CASE("Q15b-P1 comm page model: parameters group by category in order of first appearance; an empty category is General") {
    const QVector<CommUiParamSpec> vec = {spec("a", CommUiParamType::Text, QJsonValue(QString()), "连接"), spec("b", CommUiParamType::Int, QJsonValue(1)),
                                          spec("c", CommUiParamType::Bool, QJsonValue(false), "认证"), spec("d", CommUiParamType::Text, QJsonValue(QString()), "连接"),
                                          spec("e", CommUiParamType::Real, QJsonValue(0.5), "  ")};
    const QVector<CommParamGroup> g = commGroupSpecs(vec);
    REQUIRE(g.size() == 3);
    CHECK(g[0].strTitle == QStringLiteral("连接"));
    CHECK(g[0].vecIndex == QVector<int>{0, 3});   // 20261020 ZJH 类别不挨着也归一组
    CHECK(g[1].strTitle == QStringLiteral("常规"));
    CHECK(g[1].vecIndex == QVector<int>{1, 4});   // 20261020 ZJH 空白类别也是常规
    CHECK(g[2].strTitle == QStringLiteral("认证"));
    CHECK(commGroupSpecs({}).isEmpty());
}

TEST_CASE("Q15b-P1 comm page model: editor values convert to and from JSON per type; missing or mistyped values fall back to the default") {
    const CommUiParamSpec sInt = spec("port", CommUiParamType::Int, QJsonValue(1883));
    CHECK(commJsonFromEditor(sInt, QVariant(80)).toInteger() == 80);
    CHECK(commJsonFromEditor(sInt, QVariant(QStringLiteral("x"))).toInteger() == 1883);
    CHECK(commEditorFromJson(sInt, QJsonValue(42)).toLongLong() == 42);
    CHECK(commEditorFromJson(sInt, QJsonValue()).toLongLong() == 1883);
    CHECK(commEditorFromJson(sInt, QJsonValue(QStringLiteral("x"))).toLongLong() == 1883);
    const CommUiParamSpec sReal = spec("rate", CommUiParamType::Real, QJsonValue(0.5));
    CHECK(commJsonFromEditor(sReal, QVariant(2.5)).toDouble() == 2.5);
    CHECK(commEditorFromJson(sReal, QJsonValue(true)).toDouble() == 0.5);
    const CommUiParamSpec sBool = spec("tls", CommUiParamType::Bool, QJsonValue(true));
    CHECK_FALSE(commJsonFromEditor(sBool, QVariant(false)).toBool());
    CHECK(commJsonFromEditor(sBool, QVariant()).toBool());   // 20261020 ZJH 没交值：缺省
    CHECK(commEditorFromJson(sBool, QJsonValue(1)).toBool());   // 20261020 ZJH 不是布尔：缺省
    const CommUiParamSpec sPwd = spec("password", CommUiParamType::Password, QJsonValue(QString()));
    CHECK(commJsonFromEditor(sPwd, QVariant(QStringLiteral("s3"))).toString() == QStringLiteral("s3"));
    CHECK(commEditorFromJson(sPwd, QJsonValue(5)).toString().isEmpty());
    const CommUiParamSpec sQos = qosSpec();
    CHECK(commJsonFromEditor(sQos, QVariant(2)).toInt() == 2);
    CHECK(commJsonFromEditor(sQos, QVariant(9)).toInt() == 1);   // 20261020 ZJH 下标越界：缺省
    CHECK(commEditorFromJson(sQos, QJsonValue(2.0)).toInt() == 2);   // 20261020 ZJH 2.0 与 2 同一个选项
    CHECK(commEditorFromJson(sQos, QJsonValue(7)).toInt() == 1);     // 20261020 ZJH 不在选项里：缺省的下标
    CHECK(commEnumIndexOf(sQos, QJsonValue(0)) == 0);
    CHECK(commEnumIndexOf(sQos, QJsonValue(QStringLiteral("0"))) == -1);
}

TEST_CASE("Q15b-P1 comm page model: tooltips put the hint first, then key, range and default; passwords show no default") {
    CommUiParamSpec s = spec("port", CommUiParamType::Int, QJsonValue(1883));
    s.bHasMin = true;
    s.dMin = 1;
    s.bHasMax = true;
    s.dMax = 65535;
    CHECK(commParamTooltip(s) == QStringLiteral("port · 1 – 65535 · 缺省 1883"));
    s.strHint = QStringLiteral("broker port");
    s.strSuffix = QStringLiteral(" ms");
    CHECK(commParamTooltip(s) == QStringLiteral("broker port\nport · 1 – 65535 ms · 缺省 1883"));
    CommUiParamSpec p = spec("password", CommUiParamType::Password, QJsonValue(QStringLiteral("dflt")));
    CHECK(commParamTooltip(p) == QStringLiteral("password"));
    CommUiParamSpec r = spec("rate", CommUiParamType::Real, QJsonValue(0.5));
    r.bHasMax = true;
    r.dMax = 10;
    CHECK(commParamTooltip(r) == QStringLiteral("rate · … – 10 · 缺省 0.5"));
}

TEST_CASE("Q15b-P1 comm page model: field levels and the message banner rank errors first, name a field-only error, and add tidy warnings") {
    CommUiValidation v;   // 20261020 ZJH 校验结论
    CHECK(commBannerOf(v, QString()).strText.isEmpty());   // 20261020 ZJH 什么都没有：不显示
    v.vecMessages = {{QStringLiteral("info"), QStringLiteral("looks fine")}, {QStringLiteral("warning"), QStringLiteral("privileged port")}};
    v.mapFields.insert(QStringLiteral("port"), QStringLiteral("warning"));
    CommBanner b = commBannerOf(v, QString());
    CHECK(b.strLevel == QStringLiteral("warning"));
    CHECK(b.strText == QStringLiteral("privileged port\nlooks fine"));
    CHECK(commFieldLevel(v, QStringLiteral("port")) == QStringLiteral("warning"));
    CHECK(commFieldLevel(v, QStringLiteral("host")).isEmpty());
    CHECK_FALSE(v.hasError());
    // 20261020 ZJH 单项 error、没有整体 error 消息：补一句点名；压灰的项不着色、不点名
    v.mapFields.insert(QStringLiteral("user"), QStringLiteral("error"));
    v.mapFields.insert(QStringLiteral("password"), QStringLiteral("error"));
    v.lstDisabled = {QStringLiteral("password")};
    v.lstTidyWarnings = {QStringLiteral("参数「junk」插件没声明：去掉")};
    b = commBannerOf(v, QString());
    CHECK(b.strLevel == QStringLiteral("error"));
    CHECK(b.strText.startsWith(QStringLiteral("参数「user」不合")));
    CHECK_FALSE(b.strText.contains(QStringLiteral("参数「password」")));
    CHECK(b.strText.contains(QStringLiteral("junk")));
    CHECK(commFieldLevel(v, QStringLiteral("password")).isEmpty());
    CHECK(v.hasError());
    // 20261020 ZJH 有整体 error：不再补
    v.vecMessages.push_back({QStringLiteral("error"), QStringLiteral("username required")});
    b = commBannerOf(v, QString());
    CHECK(b.strText.startsWith(QStringLiteral("username required")));
    CHECK_FALSE(b.strText.contains(QStringLiteral("参数「user」")));
    // 20261020 ZJH 写回被拒：放第一行
    b = commBannerOf(CommUiValidation{}, QStringLiteral("实例名「x」已有"));
    CHECK(b.strLevel == QStringLiteral("error"));
    CHECK(b.strText == QStringLiteral("实例名「x」已有"));
    CHECK(commBannerOf(CommUiValidation{{{QStringLiteral("info"), QStringLiteral("ok")}}, {}, {}, {}}, QString()).strLevel == QStringLiteral("info"));
}

TEST_CASE("Q15b-P1 comm page model: abilities depend on permission, running state, a missing plugin and a poisoned plugin") {
    CommUiInstance i;   // 20261020 ZJH 停着的实例
    CommAbility a = commAbilityOf(i, false);
    CHECK_FALSE(a.bEdit);
    CHECK_FALSE(a.bStart);
    CHECK_FALSE(a.bStop);
    CHECK_FALSE(a.bRemove);
    CHECK(a.strWhyNot.contains(QStringLiteral("通讯设置")));
    a = commAbilityOf(i, true);
    CHECK(a.bEdit);
    CHECK(a.bStart);
    CHECK_FALSE(a.bStop);
    CHECK(a.bRemove);
    CHECK(a.strWhyNot.isEmpty());
    i.eState = CommUiState::Running;
    a = commAbilityOf(i, true);
    CHECK(a.bEdit);   // 20261020 ZJH 运行中也能改（取舍 B-b）
    CHECK_FALSE(a.bStart);
    CHECK(a.bStop);
    i.eState = CommUiState::Failed;
    i.bPoisoned = true;
    a = commAbilityOf(i, true);
    CHECK(a.bEdit);
    CHECK_FALSE(a.bStart);
    CHECK(a.strWhyNot.contains(QStringLiteral("重启程序")));
    i.bPluginMissing = true;
    i.strPlugin = QStringLiteral("gone");
    a = commAbilityOf(i, true);
    CHECK_FALSE(a.bEdit);
    CHECK_FALSE(a.bStart);
    CHECK(a.bRemove);
    CHECK(a.strWhyNot.contains(QStringLiteral("gone")));
    // 20261020 ZJH Q15b 评审 A-I4 / B-I1：没在跑但记着开机启动（起不来 / 插件没加载 / 异常过）：「停止」能按（清掉开机启动）；没记着就不能按
    CHECK_FALSE(a.bStop);
    i.bEnabled = true;
    CHECK(commAbilityOf(i, true).bStop);
    CommUiInstance f;   // 20261020 ZJH 起不来的实例
    f.eState = CommUiState::Failed;
    CHECK_FALSE(commAbilityOf(f, true).bStop);
    f.bEnabled = true;
    CHECK(commAbilityOf(f, true).bStop);
    CHECK_FALSE(commAbilityOf(f, false).bStop);   // 20261020 ZJH 没权限照样不能按
    f.eState = CommUiState::Stopped;
    CHECK(commAbilityOf(f, true).bStop);
}

TEST_CASE("Q15b review comm page model: keys that look like secrets are masked when the plugin is not loaded") {
    for (const char* sz : {"password", "Passwd", "mqttPwd", "client_secret", "apiToken", "APIKEY", "PassPhrase"}) {
        INFO(std::string(sz));   // 20261020 ZJH std::string：doctest 的 INFO 对 const char* 只打地址（记忆）
        CHECK(commLooksSecret(QString::fromLatin1(sz)));
    }
    for (const char* sz : {"host", "port", "user", "topic", "qos", "rate", "compass"}) {
        INFO(std::string(sz));
        // 20261020 ZJH compass 含 pass：宁可多打码（屏幕上少看一个值）也不漏
        CHECK(commLooksSecret(QString::fromLatin1(sz)) == (std::string(sz) == "compass"));
    }
}

TEST_CASE("Q15b-P1 comm page model: change summaries list only changed keys, mask passwords and name settings by their config spelling") {
    const QVector<CommUiParamSpec> specs = {spec("host", CommUiParamType::Text, QJsonValue(QString())), spec("password", CommUiParamType::Password, QJsonValue(QString())),
                                            spec("port", CommUiParamType::Int, QJsonValue(1883)), spec("rate", CommUiParamType::Real, QJsonValue(0.5))};
    const QJsonObject o1{{QStringLiteral("host"), QStringLiteral("a")}, {QStringLiteral("password"), QStringLiteral("old")}, {QStringLiteral("port"), 1883},
                         {QStringLiteral("rate"), 0.5}, {QStringLiteral("zz"), true}};
    const QJsonObject o2{{QStringLiteral("host"), QStringLiteral("b")}, {QStringLiteral("password"), QStringLiteral("new")}, {QStringLiteral("port"), 1883},
                         {QStringLiteral("rate"), 2.25}};
    const QString s = commParamsDiff(specs, o1, o2);
    CHECK(s == QStringLiteral("host：a → b；password：**** → ****；rate：0.5 → 2.25；zz：（已改）"));   // 20261020 ZJH 没声明的键只说改了（评审 A-I3）
    CHECK_FALSE(s.contains(QStringLiteral("old")));
    CHECK_FALSE(s.contains(QStringLiteral("new")));
    CHECK(commParamsDiff(specs, o1, o1).isEmpty());
    // 20261020 ZJH 插件没声明（例如插件没加载）的键不知道是不是密码：值一律不进审计
    const QJsonObject o3{{QStringLiteral("apiToken"), QStringLiteral("s3cret")}};
    const QString s3 = commParamsDiff({}, o3, QJsonObject{{QStringLiteral("apiToken"), QStringLiteral("other")}});
    CHECK(s3 == QStringLiteral("apiToken：（已改）"));
    CHECK_FALSE(s3.contains(QStringLiteral("s3cret")));
    CommUiInstance a;   // 20261020 ZJH 旧
    a.strName = QStringLiteral("甲");
    a.nAccess = kCommUiMonitor;
    a.strLogLevel = QStringLiteral("info");
    CommUiInstance b = a;   // 20261020 ZJH 新
    CHECK(commSettingsDiff(a, b).isEmpty());
    b.strName = QStringLiteral("乙");
    b.nAccess = kCommUiMonitor | kCommUiControl;
    b.strLogLevel = QStringLiteral("debug");
    CHECK(commSettingsDiff(a, b) == QStringLiteral("名称：甲 → 乙；访问等级：monitor → both；日志级别：info → debug"));
    b = a;
    b.nAccess = kCommUiControl;
    CHECK(commSettingsDiff(a, b) == QStringLiteral("访问等级：monitor → control"));
}

TEST_CASE("Q15b-P1 comm page model: built-in entries are gray when off, red when broken or disconnected, green when connected") {
    CommUiBuiltin b;   // 20261020 ZJH 产线控制块
    b.strConfigPath = QStringLiteral("C:/q/config/line_control.json");
    CommStatusView v = commBuiltinStatus(b);
    CHECK(v.eDot == CommDot::Stopped);
    CHECK(v.strText == QStringLiteral("没启用"));
    CHECK(v.strTip.contains(QStringLiteral("line_control.json")));
    b.strProblem = QStringLiteral("channel 缺了");
    v = commBuiltinStatus(b);
    CHECK(v.eDot == CommDot::Failed);
    CHECK(v.strText.contains(QStringLiteral("channel 缺了")));
    b.bEnabled = true;
    b.bLinkOk = true;
    v = commBuiltinStatus(b);
    CHECK(v.eDot == CommDot::Running);
    CHECK(v.strText == QStringLiteral("启用 · 连着"));
    {
        CommUiBuiltin c = b;   // 20261020 ZJH 断开、还没有原因：不带冒号（评审 B-M9）
        c.bLinkOk = false;
        c.strProblem.clear();
        CHECK(commBuiltinStatus(c).strText == QStringLiteral("启用 · 断开"));
        CHECK(commBuiltinStatus(c).eDot == CommDot::Failed);
    }
    b.bLinkOk = false;
    b.strProblem = QStringLiteral("超时");
    v = commBuiltinStatus(b);
    CHECK(v.eDot == CommDot::Failed);
    CHECK(v.strText.contains(QStringLiteral("超时")));
}
