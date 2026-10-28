// 20261020 ZJH Q15a-T2 通讯插件纯逻辑的用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15a-comm-plugin-host-design.md R4–R10）：
// 机器级配置的读写与修复、声明式参数的解析与收拾、校验结果、起实例的配置 JSON、动作解析、事件 / 结果 / 快照 JSON、事件队列、结果仓库
#include <doctest/doctest.h>
#include "CommPluginModel.h"   // 被测

#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTimeZone>

#include <chrono>
#include <cstring>
#include <string>
#include <thread>

using namespace quartz::app;   // 20261020 ZJH 被测都在应用层命名空间
using quartz::vision::LineCommand;
using quartz::vision::LineState;

namespace {   // 20261020 ZJH 本文件私有

// 20261020 ZJH 字面量 JSON → 对象（用例里写 JSON 原文好读）
QJsonObject obj(const char* szJson) {
    return QJsonDocument::fromJson(QByteArray(szJson)).object();
}

// 20261020 ZJH 紧凑 JSON 文本 → 对象（核对生成的 JSON）
QJsonObject parsed(const QByteArray& json) {
    return QJsonDocument::fromJson(json).object();
}

// 20261020 ZJH 提醒里有没有一条含这段话
bool hasWarning(const QStringList& lst, const QString& strPart) {
    for (const QString& s : lst) {
        if (s.contains(strPart)) return true;   // 20261020 ZJH 找到
    }
    return false;   // 20261020 ZJH 没有
}

// 20261020 ZJH 一份覆盖各类型的参数声明
QVector<CommParamSpec> sampleSpecs() {
    QVector<CommParamSpec> vec;   // 20261020 ZJH 解析出来的
    QStringList lstWarn;          // 20261020 ZJH 提醒
    QString strErr;               // 20261020 ZJH 错误
    const QByteArray json = R"([
        {"key": "host", "title": "主机", "category": "连接", "type": "text", "default": "127.0.0.1"},
        {"key": "port", "type": "int", "default": 1883, "min": 1, "max": 65535, "step": 1},
        {"key": "rate", "type": "real", "default": 0.5, "min": 0, "max": 1, "suffix": "Hz"},
        {"key": "tls", "type": "bool", "default": true},
        {"key": "password", "type": "password"},
        {"key": "qos", "type": "enum", "default": 1, "items": [{"value": 0, "title": "至多一次"}, {"value": 1, "title": "至少一次"}, 2]}
    ])";
    REQUIRE(parseCommParamSpecs(json, &vec, &lstWarn, &strErr));
    REQUIRE(vec.size() == 6);
    CHECK(lstWarn.isEmpty());
    return vec;   // 20261020 ZJH 交出
}

}   // namespace

// ===========================================================================
// 访问等级与配置
// ===========================================================================
TEST_CASE("Q15a-T2 comm model: access names round-trip and unknown names are refused") {
    quint32 n = 0;   // 20261020 ZJH 读出来的位
    CHECK(commAccessFromName(QStringLiteral("monitor"), &n));
    CHECK(n == kCommAccessMonitor);
    CHECK(commAccessFromName(QStringLiteral(" Control "), &n));   // 20261020 ZJH 不分大小写、去空白
    CHECK(n == kCommAccessControl);
    CHECK(commAccessFromName(QStringLiteral("both"), &n));
    CHECK(n == kCommAccessBoth);
    CHECK_FALSE(commAccessFromName(QStringLiteral("admin"), &n));
    CHECK(commAccessName(kCommAccessMonitor) == QStringLiteral("monitor"));
    CHECK(commAccessName(kCommAccessControl) == QStringLiteral("control"));
    CHECK(commAccessName(kCommAccessBoth) == QStringLiteral("both"));
    CHECK(commAccessName(0) == QStringLiteral("none"));
    CHECK(commAccessName(0x4u | kCommAccessMonitor) == QStringLiteral("monitor"));   // 20261020 ZJH 认不得的位不算
}

TEST_CASE("Q15a-T2 comm model: the machine config is repaired, not refused: bad instances are skipped, ids deduplicated, names defaulted and made unique") {
    CommPluginsConfig cfg;   // 20261020 ZJH 读出来的
    QString strErr;          // 20261020 ZJH 错误
    REQUIRE(parseCommPluginsConfig(obj(R"({
        "instances": [
            {"id": 3, "plugin": "mqtt", "name": "产线", "enabled": true, "access": "control", "logLevel": "WARN", "params": {"host": "a"}, "color": 1},
            "oops",
            {"id": 5, "name": "没有插件"},
            {"id": 3, "plugin": "rest", "name": "产线", "enabled": "yes"},
            {"plugin": "csv", "access": "root", "logLevel": "loud", "params": [1]},
            {"id": -2, "plugin": "tcp", "name": "   "},
            {"id": 1, "plugin": "opcua", "name": "产线"}
        ],
        "version": 2
    })"), &cfg, &strErr));
    const QStringList& w = cfg.lstWarnings;   // 20261020 ZJH 提醒
    REQUIRE(cfg.vecInstances.size() == 5);    // 20261020 ZJH 字符串与没有插件的两个跳过
    // 20261020 ZJH 按编号排：opcua 1、mqtt 3、rest 改号 4、csv 补号 5、tcp 补号 6（写坏的 id 当没写）
    CHECK(cfg.vecInstances[0].strPlugin == QStringLiteral("opcua"));
    CHECK(cfg.vecInstances[0].nId == 1);
    CHECK(cfg.vecInstances[1].strPlugin == QStringLiteral("mqtt"));
    CHECK(cfg.vecInstances[1].nId == 3);
    CHECK(cfg.vecInstances[2].strPlugin == QStringLiteral("rest"));
    CHECK(cfg.vecInstances[2].nId == 4);
    CHECK(cfg.vecInstances[3].strPlugin == QStringLiteral("csv"));
    CHECK(cfg.vecInstances[3].nId == 5);
    CHECK(cfg.vecInstances[4].strPlugin == QStringLiteral("tcp"));
    CHECK(cfg.vecInstances[4].nId == 6);
    // 20261020 ZJH 第一个（mqtt）照写的读
    const CommInstanceConfig& m = cfg.vecInstances[1];
    CHECK(m.strName == QStringLiteral("产线 #3"));   // 20261020 ZJH opcua 编号小、先占了「产线」
    CHECK(m.bEnabled);
    CHECK(m.nAccess == kCommAccessControl);
    CHECK(m.strLogLevel == QStringLiteral("warning"));   // 20261020 ZJH WARN 统一成 warning
    CHECK(m.objParams.value(QStringLiteral("host")).toString() == QStringLiteral("a"));
    CHECK(cfg.vecInstances[0].strName == QStringLiteral("产线"));
    CHECK(cfg.vecInstances[2].strName == QStringLiteral("产线 #4"));
    CHECK_FALSE(cfg.vecInstances[2].bEnabled);   // 20261020 ZJH "yes" 不是布尔：不启用
    // 20261020 ZJH 写错的取缺省：access → monitor（往小里收）、logLevel → info、params → 空；名字空补「插件 编号」
    CHECK(cfg.vecInstances[3].nAccess == kCommAccessMonitor);
    CHECK(cfg.vecInstances[3].strLogLevel == QStringLiteral("info"));
    CHECK(cfg.vecInstances[3].objParams.isEmpty());
    CHECK(cfg.vecInstances[3].strName == QStringLiteral("csv 5"));
    CHECK(cfg.vecInstances[4].strName == QStringLiteral("tcp 6"));
    // 20261020 ZJH 每一处修复都说了
    CHECK(hasWarning(w, QStringLiteral("「version」")));
    CHECK(hasWarning(w, QStringLiteral("「color」")));
    CHECK(hasWarning(w, QStringLiteral("第 2 个实例：不是对象")));
    CHECK(hasWarning(w, QStringLiteral("第 3 个实例：没写 plugin")));
    CHECK(hasWarning(w, QStringLiteral("实例编号 3 重复")));
    CHECK(hasWarning(w, QStringLiteral("enabled 不是 true / false")));
    CHECK(hasWarning(w, QStringLiteral("access 认不出")));
    CHECK(hasWarning(w, QStringLiteral("logLevel 认不出")));
    CHECK(hasWarning(w, QStringLiteral("params 不是对象")));
    CHECK(hasWarning(w, QStringLiteral("id 不是正整数")));
    CHECK(hasWarning(w, QStringLiteral("实例名「产线」重复")));
    CHECK(commNextInstanceId(cfg) == 7);
}

TEST_CASE("Q15a-T2 comm model: config edge cases: empty object, missing instances, instances not an array, a long name, an id at the top of the range") {
    CommPluginsConfig cfg;   // 20261020 ZJH 读出来的
    QString strErr;          // 20261020 ZJH 错误
    CHECK(parseCommPluginsConfig(QJsonObject(), &cfg, &strErr));   // 20261020 ZJH 空对象：没有实例、不提醒
    CHECK(cfg.vecInstances.isEmpty());
    CHECK(cfg.lstWarnings.isEmpty());
    CHECK(commNextInstanceId(cfg) == 1);
    CHECK(parseCommPluginsConfig(obj(R"({"x": 1})"), &cfg, &strErr));   // 20261020 ZJH 没写 instances：没有实例、提醒
    CHECK(cfg.vecInstances.isEmpty());
    CHECK(hasWarning(cfg.lstWarnings, QStringLiteral("没写 instances")));
    CHECK_FALSE(parseCommPluginsConfig(obj(R"({"instances": {}})"), &cfg, &strErr));   // 20261020 ZJH 不是数组：整份拒
    CHECK(strErr.contains(QStringLiteral("instances")));
    // 20261020 ZJH 名字超长截断；编号顶到上限时补号从 1 起找空号
    const QString strLong(kCommNameMaxChars + 10, QLatin1Char('n'));
    QJsonObject o{{QStringLiteral("instances"), QJsonArray{QJsonObject{{QStringLiteral("id"), 2147483647.0}, {QStringLiteral("plugin"), QStringLiteral("a")}, {QStringLiteral("name"), strLong}},
                                                           QJsonObject{{QStringLiteral("plugin"), QStringLiteral("b")}}}}};
    REQUIRE(parseCommPluginsConfig(o, &cfg, &strErr));
    REQUIRE(cfg.vecInstances.size() == 2);
    CHECK(cfg.vecInstances[0].nId == 1);   // 20261020 ZJH b 补到 1
    CHECK(cfg.vecInstances[1].nId == 2147483647);
    CHECK(cfg.vecInstances[1].strName.size() == kCommNameMaxChars);
    CHECK(hasWarning(cfg.lstWarnings, QStringLiteral("截断")));
    // 20261020 ZJH Q15a 评审 A-M5：最大号顶到上限时下一个可用编号从 1 起找空号（不溢出成负数）
    CHECK(commNextInstanceId(cfg) == 2);
    // 20261020 ZJH 超出 qint32 的编号算写坏
    REQUIRE(parseCommPluginsConfig(obj(R"({"instances": [{"id": 3000000000, "plugin": "a"}, {"id": 1.5, "plugin": "b"}]})"), &cfg, &strErr));
    CHECK(cfg.vecInstances[0].nId == 1);
    CHECK(cfg.vecInstances[1].nId == 2);
}

TEST_CASE("Q15a-T2 comm model: the config round-trips through JSON and a file; a missing file means no instances, a broken one is refused") {
    CommPluginsConfig cfg;   // 20261020 ZJH 原样
    CommInstanceConfig c;    // 20261020 ZJH 一个实例
    c.nId = 2;
    c.strPlugin = QStringLiteral("mqtt");
    c.strName = QStringLiteral("产线 MQTT");
    c.bEnabled = true;
    c.nAccess = kCommAccessBoth;
    c.strLogLevel = QStringLiteral("debug");
    c.objParams = obj(R"({"host": "10.0.0.5", "port": 1883})");
    cfg.vecInstances << c;
    QTemporaryDir dir;   // 20261020 ZJH 临时目录（不碰用户现场）
    REQUIRE(dir.isValid());
    const QString strPath = dir.filePath(QStringLiteral("sub/comm_plugins.json"));   // 20261020 ZJH 目录不在也要能写
    QString strErr;
    REQUIRE(saveCommPluginsConfig(strPath, cfg, &strErr));
    CommPluginsConfig back;   // 20261020 ZJH 读回来的
    REQUIRE(loadCommPluginsConfig(strPath, &back, &strErr));
    REQUIRE(back.vecInstances.size() == 1);
    CHECK(back.lstWarnings.isEmpty());
    const CommInstanceConfig& b = back.vecInstances[0];
    CHECK(b.nId == 2);
    CHECK(b.strPlugin == QStringLiteral("mqtt"));
    CHECK(b.strName == QStringLiteral("产线 MQTT"));
    CHECK(b.bEnabled);
    CHECK(b.nAccess == kCommAccessBoth);
    CHECK(b.strLogLevel == QStringLiteral("debug"));
    CHECK(b.objParams == c.objParams);
    // 20261020 ZJH 没有文件：没有实例、返回真
    CHECK(loadCommPluginsConfig(dir.filePath(QStringLiteral("none.json")), &back, &strErr));
    CHECK(back.vecInstances.isEmpty());
    // 20261020 ZJH 坏文件：拒
    QFile f(dir.filePath(QStringLiteral("bad.json")));
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write("{\"instances\": [");
    f.close();
    CHECK_FALSE(loadCommPluginsConfig(dir.filePath(QStringLiteral("bad.json")), &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("JSON")));
    CHECK(commPluginsConfigPath().endsWith(QStringLiteral("/config/comm_plugins.json")));
}

// ===========================================================================
// 声明式参数
// ===========================================================================
TEST_CASE("Q15a-T2 comm model: parameter specs are parsed with their types, ranges, items and defaults") {
    const QVector<CommParamSpec> vec = sampleSpecs();
    CHECK(vec[0].strKey == QStringLiteral("host"));
    CHECK(vec[0].strTitle == QStringLiteral("主机"));
    CHECK(vec[0].strCategory == QStringLiteral("连接"));
    CHECK(vec[0].eType == CommParamType::Text);
    CHECK(vec[0].defVal.toString() == QStringLiteral("127.0.0.1"));
    CHECK(vec[1].eType == CommParamType::Int);
    CHECK(vec[1].bHasMin);
    CHECK(vec[1].bHasMax);
    CHECK(vec[1].dMin == 1.0);
    CHECK(vec[1].dMax == 65535.0);
    CHECK(vec[1].dStep == 1.0);
    CHECK(vec[1].defVal.toInteger() == 1883);
    CHECK(vec[2].eType == CommParamType::Real);
    CHECK(vec[2].strSuffix == QStringLiteral("Hz"));
    CHECK(vec[2].defVal.toDouble() == doctest::Approx(0.5));
    CHECK(vec[3].eType == CommParamType::Bool);
    CHECK(vec[3].defVal.toBool());
    CHECK(vec[4].eType == CommParamType::Password);
    CHECK(vec[4].defVal.toString().isEmpty());   // 20261020 ZJH 没写 default：类型缺省
    CHECK(vec[5].eType == CommParamType::Enum);
    REQUIRE(vec[5].vecItems.size() == 3);         // 20261020 ZJH 对象与直接写值两种写法
    CHECK(vec[5].vecItems[0].strTitle == QStringLiteral("至多一次"));
    CHECK(vec[5].vecItems[2].value.toInt() == 2);
    CHECK(vec[5].vecItems[2].strTitle.isEmpty());
    CHECK(vec[5].defVal.toInt() == 1);
    CHECK(commParamTypeName(CommParamType::Password) == QStringLiteral("password"));
}

TEST_CASE("Q15a-T2 comm model: bad parameter specs are skipped with a warning; defaults are coerced; a non-array is refused") {
    QVector<CommParamSpec> vec;   // 20261020 ZJH 解析出来的
    QStringList w;                // 20261020 ZJH 提醒
    QString strErr;               // 20261020 ZJH 错误
    REQUIRE(parseCommParamSpecs(QByteArray(R"([
        7,
        {"key": "1bad", "type": "int"},
        {"key": "a", "type": "int", "default": 5},
        {"key": "a", "type": "text"},
        {"key": "b", "type": "colour"},
        {"key": "c", "type": "enum", "items": [true, null]},
        {"key": "d", "type": "int", "default": 2.5, "min": 3, "max": 9},
        {"key": "e", "type": "int", "default": 100, "min": 3, "max": 9},
        {"key": "f", "type": "real", "min": 5, "max": 1},
        {"key": "g", "type": "enum", "items": ["x", "y", "x"], "default": "z"},
        {"key": "h", "type": "bool", "default": "true"},
        {"key": "i.j-k", "type": "TEXT"}
    ])"), &vec, &w, &strErr));
    REQUIRE(vec.size() == 7);   // 20261020 ZJH a d e f g h i.j-k
    CHECK(vec[0].strKey == QStringLiteral("a"));
    CHECK(vec[0].defVal.toInteger() == 5);
    CHECK(vec[1].strKey == QStringLiteral("d"));
    CHECK(vec[1].defVal.toInteger() == 3);   // 20261020 ZJH 2.5 不是整数：取类型缺省 0 再落进范围 → 3
    CHECK(vec[2].defVal.toInteger() == 9);   // 20261020 ZJH 100 越界：钳到 9
    CHECK_FALSE(vec[3].bHasMin);             // 20261020 ZJH min > max：范围不要了
    CHECK_FALSE(vec[3].bHasMax);
    REQUIRE(vec[4].vecItems.size() == 2);    // 20261020 ZJH 重复的选项去掉
    CHECK(vec[4].defVal.toString() == QStringLiteral("x"));   // 20261020 ZJH 不在选项里：第一个
    CHECK_FALSE(vec[5].defVal.toBool());     // 20261020 ZJH "true" 字符串不是布尔
    CHECK(vec[6].strKey == QStringLiteral("i.j-k"));
    CHECK(vec[6].eType == CommParamType::Text);   // 20261020 ZJH 类型不分大小写
    CHECK(hasWarning(w, QStringLiteral("第 1 项：不是对象")));
    CHECK(hasWarning(w, QStringLiteral("key「1bad」写法不对")));
    CHECK(hasWarning(w, QStringLiteral("key「a」重复")));
    CHECK(hasWarning(w, QStringLiteral("type「colour」认不出")));
    CHECK(hasWarning(w, QStringLiteral("「c」是 enum 却没有可用的 items")));
    CHECK(hasWarning(w, QStringLiteral("「d」的 default 与 type 不符")));
    CHECK(hasWarning(w, QStringLiteral("「e」的 default 越界")));
    CHECK(hasWarning(w, QStringLiteral("「f」min 大于 max")));
    CHECK(hasWarning(w, QStringLiteral("「g」的 default 与 type 不符")));
    CHECK(hasWarning(w, QStringLiteral("「h」的 default 与 type 不符")));   // 20261020 ZJH 布尔参数的缺省写成字符串
    // 20261020 ZJH 空串 = 没有参数；不是数组 = 拒
    CHECK(parseCommParamSpecs(QByteArray(), &vec, &w, &strErr));
    CHECK(vec.isEmpty());
    CHECK_FALSE(parseCommParamSpecs(QByteArray(R"({"key": "a"})"), &vec, &w, &strErr));
    CHECK(strErr.contains(QStringLiteral("数组")));
    // 20261020 ZJH Q15f 评审 B-I3：控件提示——text 的 directory / file 收下（大小写不论）；别的类型、认不出的提醒后忽略，参数照常收
    w.clear();
    REQUIRE(parseCommParamSpecs(QByteArray(R"([{"key":"dir","type":"text","widget":"Directory"},{"key":"f","type":"text","widget":"file"},)"
                                           R"({"key":"n","type":"int","default":1,"widget":"directory"},{"key":"t","type":"text","widget":"color"}])"),
                                &vec, &w, &strErr));
    REQUIRE(vec.size() == 4);
    CHECK(vec[0].strWidget == QStringLiteral("directory"));
    CHECK(vec[1].strWidget == QStringLiteral("file"));
    CHECK(vec[2].strWidget.isEmpty());
    CHECK(vec[3].strWidget.isEmpty());
    CHECK(hasWarning(w, QStringLiteral("「n」的 widget「directory」认不出")));
    CHECK(hasWarning(w, QStringLiteral("「t」的 widget「color」认不出")));
}

TEST_CASE("Q15a-T2 comm model: tidying parameters keeps declared keys only, fills defaults, replaces mistyped values, clamps ranges, and never logs a value") {
    const QVector<CommParamSpec> specs = sampleSpecs();
    QStringList w;   // 20261020 ZJH 提醒
    const QJsonObject out = tidyCommParams(specs, obj(R"({
        "host": 42, "port": 70000, "rate": -1, "tls": false, "password": "s3cret", "qos": 2.0, "extra": "s3cret"
    })"), &w);
    CHECK(out.size() == 6);   // 20261020 ZJH 没声明的 extra 去掉
    CHECK_FALSE(out.contains(QStringLiteral("extra")));
    CHECK(out.value(QStringLiteral("host")).toString() == QStringLiteral("127.0.0.1"));   // 20261020 ZJH 数字不是文本：取缺省
    CHECK(out.value(QStringLiteral("port")).toInteger() == 65535);                        // 20261020 ZJH 越界：钳
    CHECK(out.value(QStringLiteral("rate")).toDouble() == 0.0);
    CHECK_FALSE(out.value(QStringLiteral("tls")).toBool());
    CHECK(out.value(QStringLiteral("password")).toString() == QStringLiteral("s3cret"));
    CHECK(out.value(QStringLiteral("qos")).toInt() == 2);                                 // 20261020 ZJH 2.0 与选项 2 是同一个值
    CHECK(hasWarning(w, QStringLiteral("参数「extra」插件没声明")));
    CHECK(hasWarning(w, QStringLiteral("参数「host」不合（要 text）")));
    CHECK(hasWarning(w, QStringLiteral("参数「port」越界")));
    CHECK(hasWarning(w, QStringLiteral("参数「rate」越界")));
    CHECK_FALSE(hasWarning(w, QStringLiteral("s3cret")));   // 20261020 ZJH 提醒里不出现值（可能是密码）
    // 20261020 ZJH 缺的补缺省、不提醒；整数参数写小数取缺省；枚举不在选项里取缺省
    w.clear();
    const QJsonObject out2 = tidyCommParams(specs, obj(R"({"port": 80.5, "qos": 7})"), &w);
    CHECK(out2.value(QStringLiteral("host")).toString() == QStringLiteral("127.0.0.1"));
    CHECK(out2.value(QStringLiteral("tls")).toBool());
    CHECK(out2.value(QStringLiteral("port")).toInteger() == 1883);
    CHECK(out2.value(QStringLiteral("qos")).toInt() == 1);
    CHECK(w.size() == 2);   // 20261020 ZJH 只有 port 与 qos 两条
}

// ===========================================================================
// 校验结果与起实例的配置
// ===========================================================================
TEST_CASE("Q15a-T2 comm model: validation results are parsed; any error, overall or per field, blocks starting") {
    CommValidation v;   // 20261020 ZJH 解析出来的
    REQUIRE(parseCommValidation(QByteArray(R"({
        "messages": [{"level": "WARN", "text": "没开 TLS"}, "只是一句话", {"level": "fatal", "text": "?"}, 3],
        "fields": {"port": "error", "host": "warning"},
        "disabled": ["password", 5]
    })"), &v));
    REQUIRE(v.vecMessages.size() == 3);
    CHECK(v.vecMessages[0].strLevel == QStringLiteral("warning"));
    CHECK(v.vecMessages[0].strText == QStringLiteral("没开 TLS"));
    CHECK(v.vecMessages[1].strLevel == QStringLiteral("info"));
    CHECK(v.vecMessages[2].strLevel == QStringLiteral("info"));   // 20261020 ZJH 认不出的级别当 info
    CHECK(v.mapFields.value(QStringLiteral("port")) == QStringLiteral("error"));
    CHECK(v.mapFields.value(QStringLiteral("host")) == QStringLiteral("warning"));
    CHECK(v.lstDisabled == QStringList{QStringLiteral("password")});
    CHECK(v.hasError());   // 20261020 ZJH 单项有错
    // 20261020 ZJH 只有警告：能起；整体有错：不能起
    REQUIRE(parseCommValidation(QByteArray(R"({"messages": [{"level": "warning", "text": "x"}], "fields": {"a": "info"}})"), &v));
    CHECK_FALSE(v.hasError());
    REQUIRE(parseCommValidation(QByteArray(R"({"messages": [{"level": "error", "text": "x"}]})"), &v));
    CHECK(v.hasError());
    CHECK(parseCommValidation(QByteArray("  "), &v));   // 20261020 ZJH 空 = 没有消息
    CHECK(v.vecMessages.isEmpty());
    CHECK_FALSE(v.hasError());
    CHECK_FALSE(parseCommValidation(QByteArray("[1]"), &v));
}

TEST_CASE("Q15a-T2 comm model: the start config handed to a plugin carries id, name, the granted access, log level and tidied params") {
    CommInstanceConfig c;   // 20261020 ZJH 实例
    c.nId = 4;
    c.strName = QStringLiteral("产线");
    c.nAccess = kCommAccessBoth;
    c.strLogLevel = QStringLiteral("warning");
    c.objParams = obj(R"({"raw": 1})");
    const QJsonObject o = parsed(commStartConfigJson(c, kCommAccessMonitor, obj(R"({"port": 1883})")));
    CHECK(o.value(QStringLiteral("id")).toInt() == 4);
    CHECK(o.value(QStringLiteral("name")).toString() == QStringLiteral("产线"));
    CHECK(o.value(QStringLiteral("access")).toString() == QStringLiteral("monitor"));   // 20261020 ZJH 实际授予，不是想要的
    CHECK(o.value(QStringLiteral("logLevel")).toString() == QStringLiteral("warning"));
    CHECK(o.value(QStringLiteral("params")).toObject() == obj(R"({"port": 1883})"));    // 20261020 ZJH 收拾后的，不是原样
    int nLevel = -1;   // 20261020 ZJH 日志级别
    CHECK(commLogLevelFromName(QStringLiteral("Debug"), &nLevel));
    CHECK(nLevel == QUARTZ_COMM_LOG_DEBUG);
    CHECK(commLogLevelFromName(QStringLiteral("warn"), &nLevel));
    CHECK(nLevel == QUARTZ_COMM_LOG_WARN);
    CHECK_FALSE(commLogLevelFromName(QStringLiteral("trace"), &nLevel));
}

// ===========================================================================
// 动作
// ===========================================================================
TEST_CASE("Q15a-T2 comm model: the nine actions map to command codes 1 to 9 and names are case-sensitive") {
    const char* aNames[] = {"SelectModeAutomatic", "PrepareRecipe", "UnprepareRecipe", "StartSingleJob", "StartContinuous", "Halt", "Reset", "Stop", "Abort"};
    for (int i = 0; i < 9; ++i) {
        CommAction a;      // 20261020 ZJH 解析出来的
        QString strWhy;    // 20261020 ZJH 拒因
        const QByteArray json = QByteArray("{\"action\": \"") + aNames[i] + "\", \"recipeId\": 2}";
        INFO(aNames[i]);
        REQUIRE(parseCommAction(json, &a, &strWhy));
        CHECK(static_cast<int>(a.eCmd) == i + 1);
        CHECK(a.strAction == QString::fromLatin1(aNames[i]));
        CHECK(commActionName(a.eCmd) == QString::fromLatin1(aNames[i]));
    }
    CHECK(commActionName(LineCommand::DequeueResult).isEmpty());      // 20261020 ZJH 不是插件能发的
    CHECK(commActionName(LineCommand::AcknowledgeError).isEmpty());
    CommAction a;
    QString strWhy;
    CHECK_FALSE(parseCommAction(QByteArray(R"({"action": "stop"})"), &a, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("stop")));
    CHECK_FALSE(parseCommAction(QByteArray(R"({"action": "DequeueResult"})"), &a, &strWhy));
    CHECK_FALSE(parseCommAction(QByteArray(R"({"recipeId": 1})"), &a, &strWhy));
}

TEST_CASE("Q15a-T2 comm model: action fields: recipe id must be an integer, PrepareRecipe needs one, ids must be short strings, userId comes back as given") {
    CommAction a;      // 20261020 ZJH 解析出来的
    QString strWhy;    // 20261020 ZJH 拒因
    REQUIRE(parseCommAction(QByteArray(R"({"action": "StartContinuous", "measId": "M-1", "partId": "P-2", "userId": {"seq": 7}, "future": true})"), &a, &strWhy));
    CHECK(a.eCmd == LineCommand::StartContinuous);
    CHECK_FALSE(a.bRecipeIdInUse);
    CHECK(a.strMeasId == QStringLiteral("M-1"));
    CHECK(a.strPartId == QStringLiteral("P-2"));
    CHECK(a.userId.toObject().value(QStringLiteral("seq")).toInt() == 7);   // 20261020 ZJH 原样
    REQUIRE(parseCommAction(QByteArray(R"({"action": "PrepareRecipe", "recipeId": 12, "measId": null})"), &a, &strWhy));
    CHECK(a.bRecipeIdInUse);
    CHECK(a.nRecipeId == 12);
    CHECK(a.strMeasId.isEmpty());   // 20261020 ZJH null = 没带
    CHECK(a.userId.isNull());       // 20261020 ZJH 没带 userId = null
    CHECK_FALSE(parseCommAction(QByteArray(R"({"action": "PrepareRecipe"})"), &a, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("recipeId")));
    CHECK_FALSE(parseCommAction(QByteArray(R"({"action": "PrepareRecipe", "recipeId": 1.5})"), &a, &strWhy));
    CHECK_FALSE(parseCommAction(QByteArray(R"({"action": "PrepareRecipe", "recipeId": "3"})"), &a, &strWhy));
    CHECK_FALSE(parseCommAction(QByteArray(R"({"action": "PrepareRecipe", "recipeId": 4294967296})"), &a, &strWhy));
    CHECK_FALSE(parseCommAction(QByteArray(R"({"action": "StartSingleJob", "measId": 17})"), &a, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("measId")));
    // 20261020 ZJH 正好上限的号能过，多一个字符拒
    const QByteArray strMax(kCommIdMaxChars, 'x');
    CHECK(parseCommAction(QByteArray(R"({"action": "StartSingleJob", "partId": ")") + strMax + "\"}", &a, &strWhy));
    CHECK(a.strPartId.size() == kCommIdMaxChars);
    CHECK_FALSE(parseCommAction(QByteArray(R"({"action": "StartSingleJob", "partId": ")") + strMax + "x\"}", &a, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("partId")));
    CHECK_FALSE(parseCommAction(QByteArray("not json"), &a, &strWhy));
    CHECK_FALSE(parseCommAction(QByteArray("[]"), &a, &strWhy));
}

// ===========================================================================
// 事件、结果与快照
// ===========================================================================
TEST_CASE("Q15a-T2 comm model: event payloads are compact JSON with fixed field names") {
    CHECK(commStateName(LineState::Running) == QStringLiteral("ContinuousExecution"));   // 20261020 ZJH 照 MERLIC
    CHECK(commStateName(LineState::SingleExecution) == QStringLiteral("SingleExecution"));
    CHECK(commStateName(LineState::Halted) == QStringLiteral("Halted"));
    CHECK(commEventStateChanged(LineState::Ready, LineState::Running, 136, false, false) ==
          QByteArray(R"({"busy":false,"from":"Ready","stateCode":136,"takenOver":false,"to":"ContinuousExecution"})"));
    CHECK(parsed(commEventStateChanged(LineState::Ready, LineState::Ready, 264, false, true)).value(QStringLiteral("takenOver")).toBool());
    CHECK(commEventEmpty() == QByteArray("{}"));
    CHECK(commEventReady(7) == QByteArray(R"({"jobId":7})"));
    CHECK(commEventRecipe(5) == QByteArray(R"({"recipeNo":5})"));
    CHECK(commEventJobStarted(9, 5, true, QStringLiteral("M"), QString()) ==
          QByteArray(R"({"continuous":true,"jobId":9,"measId":"M","partId":"","recipeNo":5})"));
    CHECK(commEventError(0x2110, QStringLiteral("起不来"), QStringLiteral("插件:甲")) ==
          QStringLiteral(R"({"code":8464,"source":"插件:甲","why":"起不来"})").toUtf8());
    CHECK(commEventActionDone(3, QJsonValue(QStringLiteral("u")), QStringLiteral("Stop"), true, 1, QString(), 0) ==
          QByteArray(R"({"action":"Stop","actionId":3,"code":1,"jobId":0,"ok":true,"userId":"u","why":""})"));
    CHECK(parsed(commEventActionDone(3, QJsonValue(), QStringLiteral("Stop"), true, 1, QString(), 0)).value(QStringLiteral("userId")).isNull());
    CHECK(parsed(commEventActionDone(4, QJsonValue(), QStringLiteral("StartSingleJob"), true, 1, QString(), 12)).value(QStringLiteral("jobId")).toInt() == 12);
    // 20261020 ZJH Q15a 评审 A-M10：查询的写法——放得下整份写、返回含结尾 0 的字节数；放不下只写一个结尾 0（不判返回值的插件读到空串）
    char szBuf[8];
    std::memset(szBuf, 'z', sizeof(szBuf));
    CHECK(quartzCommPutStr(szBuf, sizeof(szBuf), "abc") == 4);
    CHECK(std::string(szBuf) == "abc");
    std::memset(szBuf, 'z', sizeof(szBuf));
    CHECK(quartzCommPutStr(szBuf, 3, "abc") == 4);
    CHECK(szBuf[0] == '\0');
    CHECK(szBuf[1] == 'z');   // 20261020 ZJH 不写半份
    CHECK(quartzCommPutStr(nullptr, 0, "abcdef") == 7);
    CHECK(quartzCommPutStr(szBuf, sizeof(szBuf), nullptr) == 0);
    // 20261020 ZJH 丢弃数插在最前面
    CHECK(commWithDropped(QByteArray("{}"), 3) == QByteArray(R"({"dropped":3})"));
    CHECK(commWithDropped(QByteArray(R"({"recipeNo":5})"), 2) == QByteArray(R"({"dropped":2,"recipeNo":5})"));
    CHECK(commWithDropped(QByteArray(R"({"recipeNo":5})"), 0) == QByteArray(R"({"recipeNo":5})"));
    CHECK(commWithDropped(QByteArray("[1]"), 4) == QByteArray("[1]"));
}

TEST_CASE("Q15a-T2 comm model: a result record becomes JSON with ISO timestamps, names, judgement and typed values") {
    quartz::vision::LineResultRecord rec;   // 20261020 ZJH 一条结果
    rec.nResultId = 12;
    rec.nJobId = 4;
    rec.nRecipeNo = 3;
    rec.eState = quartz::vision::LineResultState::Completed;
    rec.nJudge = quartz::vision::linejudge::kNg;
    rec.strStation = QStringLiteral("甲");
    rec.nWallMs = QDateTime(QDate(2026, 10, 20), QTime(1, 2, 3, 456), QTimeZone(QTimeZone::UTC)).toMSecsSinceEpoch();
    rec.nJobStartMs = 0;   // 20261020 ZJH 没有：null
    rec.strMeasId = QStringLiteral("M-1");
    quartz::vision::ExposedValue v1;   // 20261020 ZJH 有效的单精度
    v1.strName = QStringLiteral("宽度");
    v1.eType = quartz::vision::ExposeType::Real;
    v1.nSlot = 2;
    v1.value = 0.1f;
    v1.nFlags = quartz::vision::exposeflag::kValid;
    v1.lstValues = {QVariant(1.5f), QVariant()};
    quartz::vision::ExposedValue v2;   // 20261020 ZJH 无效的
    v2.strName = QStringLiteral("通过");
    v2.eType = quartz::vision::ExposeType::Bool;
    v2.value = true;
    v2.nFlags = 0;
    v2.lstValues = {QVariant(true)};   // 20261020 ZJH 无效的项即使有多值也不写 values
    quartz::vision::ExposedValue v3;   // 20261020 ZJH 有效的整数与字符串
    v3.strName = QStringLiteral("码");
    v3.eType = quartz::vision::ExposeType::DInt;
    v3.value = static_cast<qint32>(-7);
    v3.nFlags = quartz::vision::exposeflag::kValid;
    quartz::vision::ExposedValue v4;
    v4.strName = QStringLiteral("条码");
    v4.eType = quartz::vision::ExposeType::String;
    v4.value = QStringLiteral("AB12");
    v4.nFlags = quartz::vision::exposeflag::kValid;
    rec.vecValues = {v1, v2, v3, v4};
    const QJsonObject o = parsed(commEventResult(rec));
    CHECK(o.value(QStringLiteral("resultId")).toInt() == 12);
    CHECK(o.value(QStringLiteral("jobId")).toInt() == 4);
    CHECK(o.value(QStringLiteral("recipeNo")).toInt() == 3);
    CHECK(o.value(QStringLiteral("state")).toString() == QStringLiteral("Completed"));
    CHECK(o.value(QStringLiteral("judge")).toString() == QStringLiteral("NG"));
    CHECK(o.value(QStringLiteral("station")).toString() == QStringLiteral("甲"));
    CHECK(o.value(QStringLiteral("timestamp")).toString() == QStringLiteral("2026-10-20T01:02:03.456Z"));
    CHECK(o.value(QStringLiteral("jobStart")).isNull());
    CHECK(o.value(QStringLiteral("measId")).toString() == QStringLiteral("M-1"));
    CHECK(o.value(QStringLiteral("partId")).toString().isEmpty());
    const QJsonArray arr = o.value(QStringLiteral("values")).toArray();
    REQUIRE(arr.size() == 4);
    const QJsonObject a1 = arr[0].toObject();
    CHECK(a1.value(QStringLiteral("name")).toString() == QStringLiteral("宽度"));
    CHECK(a1.value(QStringLiteral("type")).toString() == QStringLiteral("REAL"));
    CHECK(a1.value(QStringLiteral("slot")).toInt() == 2);
    CHECK(a1.value(QStringLiteral("valid")).toBool());
    CHECK(a1.value(QStringLiteral("value")).toDouble() == 0.1);   // 20261020 ZJH 单精度按 7 位写：恰好 0.1
    REQUIRE(a1.value(QStringLiteral("values")).toArray().size() == 2);
    CHECK(a1.value(QStringLiteral("values")).toArray()[0].toDouble() == 1.5);
    CHECK(a1.value(QStringLiteral("values")).toArray()[1].isNull());
    const QJsonObject a2 = arr[1].toObject();
    CHECK_FALSE(a2.value(QStringLiteral("valid")).toBool());
    CHECK(a2.value(QStringLiteral("value")).isNull());            // 20261020 ZJH 无效写 null
    CHECK_FALSE(a2.contains(QStringLiteral("values")));
    CHECK(arr[2].toObject().value(QStringLiteral("value")).toInteger() == -7);
    CHECK(arr[2].toObject().value(QStringLiteral("type")).toString() == QStringLiteral("DINT"));
    CHECK(arr[3].toObject().value(QStringLiteral("value")).toString() == QStringLiteral("AB12"));
    // 20261020 ZJH 别的状态与判定的写法
    rec.eState = quartz::vision::LineResultState::Aborted;
    rec.nJudge = quartz::vision::linejudge::kUnknown;
    rec.nJobStartMs = rec.nWallMs - 1000;
    const QJsonObject o2 = commResultJson(rec);
    CHECK(o2.value(QStringLiteral("state")).toString() == QStringLiteral("Aborted"));
    CHECK(o2.value(QStringLiteral("judge")).toString() == QStringLiteral("Unknown"));
    CHECK(o2.value(QStringLiteral("jobStart")).toString() == QStringLiteral("2026-10-20T01:02:02.456Z"));
    // 20261020 ZJH Q15f-P1：计时——没有写 null（上面那条），有就写起止 ISO 与两个毫秒数
    CHECK(o.contains(QStringLiteral("timing")));
    CHECK(o.value(QStringLiteral("timing")).isNull());
    rec.timing.bValid = true;
    rec.timing.nStartMs = rec.nWallMs - 104;
    rec.timing.nEndMs = rec.nWallMs;
    rec.timing.nAcqUs = 368;      // 20261020 ZJH 0.368 ms
    rec.timing.nProcUs = 103500;  // 20261020 ZJH 103.5 ms
    const QJsonObject oTiming = parsed(commEventResult(rec)).value(QStringLiteral("timing")).toObject();   // 20261020 ZJH 经紧凑写法再读回
    CHECK(oTiming.value(QStringLiteral("execStart")).toString() == QStringLiteral("2026-10-20T01:02:03.352Z"));
    CHECK(oTiming.value(QStringLiteral("execEnd")).toString() == QStringLiteral("2026-10-20T01:02:03.456Z"));
    CHECK(oTiming.value(QStringLiteral("acqMs")).toDouble() == 0.368);
    CHECK(oTiming.value(QStringLiteral("procMs")).toDouble() == 103.5);
    CHECK(commEventResult(rec).contains(R"("acqMs":0.368)"));   // 20261020 ZJH 最短写法（插件按原文写进 CSV）
    // 20261020 ZJH 评审 A-M3：两工位求和 50.1 + 40.2 ms 若按 double 累加会写成 90.30000000000001；整数微秒累加后一次除法是干净的
    rec.timing.nProcUs = 50100 + 40200;
    CHECK(commEventResult(rec).contains(R"("procMs":90.3)"));
    CHECK_FALSE(commEventResult(rec).contains(R"("procMs":90.30000)"));
    rec.timing = quartz::vision::LineTiming();   // 20261020 ZJH 还原：下面的用例不看计时
    rec.eState = quartz::vision::LineResultState::Failed;
    rec.nJudge = quartz::vision::linejudge::kOk;
    CHECK(commResultJson(rec).value(QStringLiteral("state")).toString() == QStringLiteral("Failed"));
    CHECK(commResultJson(rec).value(QStringLiteral("judge")).toString() == QStringLiteral("OK"));
}

TEST_CASE("Q15a-T2 comm model: status and recipe snapshots") {
    CommStatusSnapshot s;   // 20261020 ZJH 快照
    s.eState = LineState::Ready;
    s.nStateCode = 40;
    s.bBusy = true;
    s.bTakenOver = true;
    s.bRemote = true;
    s.nRecipeNo = 3;
    s.nJobId = 0;
    s.nLastResultId = 17;
    const QJsonObject o = parsed(commStatusJson(s));
    CHECK(o.value(QStringLiteral("state")).toString() == QStringLiteral("Ready"));
    CHECK(o.value(QStringLiteral("stateName")).toString() == QStringLiteral("就绪"));
    CHECK(o.value(QStringLiteral("stateCode")).toInt() == 40);
    CHECK(o.value(QStringLiteral("busy")).toBool());
    CHECK(o.value(QStringLiteral("takenOver")).toBool());
    CHECK(o.value(QStringLiteral("remote")).toBool());
    CHECK(o.value(QStringLiteral("recipeNo")).toInt() == 3);
    CHECK(o.value(QStringLiteral("jobId")).toInt() == 0);
    CHECK(o.value(QStringLiteral("lastResultId")).toInt() == 17);
    CHECK(commRecipesJson({{1, QStringLiteral("甲"), false}, {2, QStringLiteral("乙"), true}}) ==
          QStringLiteral(R"([{"name":"甲","prepared":false,"recipeNo":1},{"name":"乙","prepared":true,"recipeNo":2}])").toUtf8());
    CHECK(commRecipesJson({}) == QByteArray("[]"));
}

// ===========================================================================
// 事件队列与结果仓库
// ===========================================================================
TEST_CASE("Q15a-T2 comm model: the event queue drops the oldest when full and reports the count on the next event taken") {
    CommEventQueue q(3);   // 20261020 ZJH 容量 3
    for (int i = 1; i <= 5; ++i) q.push(QUARTZ_COMM_EVENT_RECIPE_PREPARED, commEventRecipe(i));   // 20261020 ZJH 放 5 个：1、2 被丢
    CHECK(q.size() == 3);
    CHECK(q.droppedTotal() == 2);
    int nType = 0;      // 20261020 ZJH 类型
    QByteArray json;    // 20261020 ZJH 载荷
    REQUIRE(q.wait(0, &nType, &json));
    CHECK(nType == QUARTZ_COMM_EVENT_RECIPE_PREPARED);
    CHECK(json == QByteArray(R"({"dropped":2,"recipeNo":3})"));   // 20261020 ZJH 第一个取出的带丢弃数
    REQUIRE(q.wait(0, &nType, &json));
    CHECK(json == QByteArray(R"({"recipeNo":4})"));               // 20261020 ZJH 告诉过一次就不再带
    REQUIRE(q.wait(0, &nType, &json));
    CHECK(json == QByteArray(R"({"recipeNo":5})"));
    CHECK_FALSE(q.wait(20, &nType, &json));   // 20261020 ZJH 空了：等到超时
    CHECK(q.droppedTotal() == 2);   // 20261020 ZJH 累计（界面显示）
    // 20261020 ZJH Q15a 评审 A-M7：关闭之后排着的照样取得到，取完不再等（一直等也立即返回）
    q.push(QUARTZ_COMM_EVENT_SHUTDOWN, commEventEmpty());
    CHECK_FALSE(q.closed());
    q.close();
    CHECK(q.closed());
    REQUIRE(q.wait(-1, &nType, &json));
    CHECK(nType == QUARTZ_COMM_EVENT_SHUTDOWN);
    QElapsedTimer t;   // 20261020 ZJH 不等
    t.start();
    CHECK_FALSE(q.wait(-1, &nType, &json));
    CHECK_FALSE(q.wait(5000, &nType, &json));
    CHECK(t.elapsed() < 1000);
    CommEventQueue q0(0);           // 20261020 ZJH 容量至少 1
    q0.push(1, commEventEmpty());
    q0.push(2, commEventEmpty());
    CHECK(q0.size() == 1);
}

TEST_CASE("Q15a-T2 comm model: a waiting consumer is woken by a push from another thread") {
    CommEventQueue q;   // 20261020 ZJH 缺省容量
    std::thread t([&q] {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));   // 20261020 ZJH 让消费者先等上
        q.push(QUARTZ_COMM_EVENT_SHUTDOWN, commEventEmpty());
    });
    int nType = 0;      // 20261020 ZJH 类型
    QByteArray json;    // 20261020 ZJH 载荷
    const bool bGot = q.wait(5000, &nType, &json);   // 20261020 ZJH 最多等 5 s
    t.join();
    CHECK(bGot);
    CHECK(nType == QUARTZ_COMM_EVENT_SHUTDOWN);
    // 20261020 ZJH 一直等（-1）也能被叫醒
    std::thread t2([&q] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        q.push(QUARTZ_COMM_EVENT_READY, commEventEmpty());
    });
    CHECK(q.wait(-1, &nType, &json));
    t2.join();
    CHECK(nType == QUARTZ_COMM_EVENT_READY);
    // 20261020 ZJH 别的线程关闭队列：一直等着的也被叫醒、返回假（宿主停实例时插件线程不会卡在 waitEvent 里）
    std::thread t3([&q] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        q.close();
    });
    CHECK_FALSE(q.wait(-1, &nType, &json));
    t3.join();
}

TEST_CASE("Q15a-T2 comm model: the result store keeps the newest N, finds by id, 0 means the newest, and lists oldest first") {
    CommResultStore st(3);   // 20261020 ZJH 留 3 条
    CHECK(st.get(0).isEmpty());
    CHECK(st.latest(5) == QByteArray("[]"));
    for (quint32 i = 1; i <= 5; ++i) st.add(i, QByteArray("{\"id\":") + QByteArray::number(i) + '}');
    CHECK(st.size() == 3);
    CHECK(st.get(0) == QByteArray(R"({"id":5})"));
    CHECK(st.get(3) == QByteArray(R"({"id":3})"));
    CHECK(st.get(2).isEmpty());   // 20261020 ZJH 太旧：丢了
    CHECK(st.get(9).isEmpty());
    CHECK(st.latest(2) == QByteArray(R"([{"id":4},{"id":5}])"));
    CHECK(st.latest(10) == QByteArray(R"([{"id":3},{"id":4},{"id":5}])"));
    CHECK(st.latest(0) == QByteArray("[]"));
    CHECK(st.latest(-1) == QByteArray("[]"));
    CHECK(QJsonDocument::fromJson(st.latest(3)).array().size() == 3);   // 20261020 ZJH 拼出来的是合法 JSON
}
