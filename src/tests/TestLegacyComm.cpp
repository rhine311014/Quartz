// 20261102 ZJH 第 3 刀 P3（U2 删 BV，用户 11-02 拍 D2）：老方案通信段里基恩士上位链路的 BV 口径（pcLinkBv）通道打开时换成普通上位链路（LegacyComm.h）。
// 钉住四件事：一条通道怎么换（类型改 pcLink、BV 独有的三个键拿掉、通用键与通道级键原样、和普通口径不一样的设置点名）；
// 别的协议一字不动；整份方案换完置脏、只告警一句并点名通道，再来一遍什么都不做；装载老文件（主文件与备份两条路）时真的走到这里。
// 过滤用 ASCII 文件名：build/Debug/quartz_tests.exe -sf="*TestLegacyComm*"
#include <doctest/doctest.h>

#include "CommConfig.h"     // 换完的通道要被普通上位链路的解析原样收下
#include "LegacyComm.h"     // 被测
#include "RecipeDoc.h"      // loadSolutionFile
#include "Solution.h"
#include "ToolRegistry.h"   // 空注册表：零工位用不到算子规格

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <algorithm>

using namespace quartz::vision;

namespace {

// 20261102 ZJH 一条 BV 口径通道：三个 BV 键都和普通上位链路不一样，外加通用键 unitId、通道级键与一个未知键
QJsonObject bvChannel(const QString& strName) {
    return QJsonObject{
        {QStringLiteral("name"), strName},
        {QStringLiteral("kind"), QStringLiteral("master")},
        {QStringLiteral("transport"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tcpClient")}, {QStringLiteral("host"), QStringLiteral("192.168.0.10")},
                                                  {QStringLiteral("port"), 8501}}},
        {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("pcLinkBv")}, {QStringLiteral("terminator"), QStringLiteral("crlf")},
                                                 {QStringLiteral("maxWords"), 200}, {QStringLiteral("openLinkOnE1"), true}, {QStringLiteral("unitId"), 3}}},
        {QStringLiteral("requestTimeoutMs"), 800},
        {QStringLiteral("addrPrefix"), QStringLiteral("DM")},
        {QStringLiteral("reconnectIntervalMs"), 1500},
        {QStringLiteral("keepLinkOnTimeout"), true},   // 20261102 ZJH 已删的通道级键（超时不断链）：老文件里还会有
        {QStringLiteral("note"), QStringLiteral("现场 2 号机")}};   // 20261102 ZJH 未知的通道级键：原样留
}

// 20261102 ZJH 一条别的协议的通道（只写名字与协议类型）
QJsonObject otherChannel(const QString& strName, const QString& strType) {
    return QJsonObject{{QStringLiteral("name"), strName}, {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), strType}}}};
}

// 20261102 ZJH 只把 protocol 段换成给定的（造各种 BV 设置组合用）
QJsonObject withProtocol(const QJsonObject& ch, const QJsonObject& proto) {
    QJsonObject out = ch;
    out.insert(QStringLiteral("protocol"), proto);
    return out;
}

// 20261102 ZJH 告警里提到某个字样的条数
int countMentions(const QStringList& lst, const QString& str) {
    return static_cast<int>(std::count_if(lst.cbegin(), lst.cend(), [&str](const QString& s) { return s.contains(str); }));
}

}   // namespace

TEST_CASE("K3 legacy comm: a pcLinkBv channel becomes pcLink, BV-only keys are dropped, the rest is kept and differing settings are listed") {
    const QJsonObject bv = bvChannel(QStringLiteral("kv1"));
    REQUIRE(isLegacyPcLinkBvChannel(bv));
    QStringList lstLost;
    const QJsonObject out = legacyPcLinkBvChannelToPcLink(bv, &lstLost);
    // 20261102 ZJH protocol 段：类型改 pcLink、通用键 unitId 留、BV 独有的三个键拿掉
    CHECK(out.value(QStringLiteral("protocol")).toObject() == QJsonObject{{QStringLiteral("type"), QStringLiteral("pcLink")}, {QStringLiteral("unitId"), 3}});
    CHECK_FALSE(isLegacyPcLinkBvChannel(out));
    // 20261102 ZJH protocol 之外的键一字不动（通道级的 addrPrefix / 超时 / 重连、已删的超时不断链、未知键）
    QJsonObject outRest = out;
    QJsonObject bvRest = bv;
    outRest.remove(QStringLiteral("protocol"));
    bvRest.remove(QStringLiteral("protocol"));
    CHECK(outRest == bvRest);
    // 20261102 ZJH 三项都和普通上位链路（CR、64 字、不开链路）不一样：各点一句
    INFO(lstLost.join(QLatin1Char('\n')).toStdString());
    REQUIRE(lstLost.size() == 3);
    CHECK(lstLost[0].contains(QStringLiteral("CRLF")));   // 20261102 ZJH 大小写不论，按大写报
    CHECK(lstLost[1].contains(QStringLiteral("200")));
    CHECK(lstLost[2].contains(QStringLiteral("E1")));
    // 20261102 ZJH 换完的通道普通上位链路的解析原样收下
    quartz::comm::CommConfig cfg;
    QString strErr;
    REQUIRE_MESSAGE(quartz::comm::CommConfig::fromJson(QJsonObject{{QStringLiteral("channels"), QJsonArray{out}}}, &cfg, &strErr), strErr.toStdString());
    REQUIRE(cfg.channels.size() == 1);
    CHECK(cfg.channels[0].strProtocol == QStringLiteral("pcLink"));
    CHECK(cfg.channels[0].strAddrPrefix == QStringLiteral("DM"));
    CHECK(cfg.channels[0].nReconnectIntervalMs == 1500);
    // 20261102 ZJH 已删的通道级键 keepLinkOnTimeout：不拦装载，当未知键原样留着（不起作用）
    CHECK(cfg.channels[0].extra.value(QStringLiteral("keepLinkOnTimeout")).toBool());
    // 20261102 ZJH 原样的 BV 口径通道现在被拒（白名单里没有了），点名协议
    CHECK_FALSE(quartz::comm::CommConfig::fromJson(QJsonObject{{QStringLiteral("channels"), QJsonArray{bv}}}, &cfg, &strErr));
    CHECK(strErr.contains(QStringLiteral("pcLinkBv")));

    // 20261102 ZJH 设置和普通上位链路对得上（CR、64 字、不开链路）：照换，什么都不点名
    const QJsonObject bvPlain = withProtocol(bv, QJsonObject{{QStringLiteral("type"), QStringLiteral("pcLinkBv")}, {QStringLiteral("terminator"), QStringLiteral(" cr ")},
                                                             {QStringLiteral("maxWords"), 64}, {QStringLiteral("openLinkOnE1"), false}});
    lstLost.clear();
    CHECK(legacyPcLinkBvChannelToPcLink(bvPlain, &lstLost).value(QStringLiteral("protocol")).toObject() == QJsonObject{{QStringLiteral("type"), QStringLiteral("pcLink")}});
    CHECK(lstLost.isEmpty());
    // 20261102 ZJH 只写了类型：BV 口径当时按缺省一帧 200 字——和 64 不一样，点这一项
    lstLost.clear();
    legacyPcLinkBvChannelToPcLink(withProtocol(bv, QJsonObject{{QStringLiteral("type"), QStringLiteral("pcLinkBv")}}), &lstLost);
    REQUIRE(lstLost.size() == 1);
    CHECK(lstLost[0].contains(QStringLiteral("200")));
    // 20261102 ZJH 一帧字数超出 KV 硬上限：按 BV 口径当时的钳位报 1000
    lstLost.clear();
    legacyPcLinkBvChannelToPcLink(withProtocol(bv, QJsonObject{{QStringLiteral("type"), QStringLiteral("pcLinkBv")}, {QStringLiteral("maxWords"), 5000}}), &lstLost);
    REQUIRE(lstLost.size() == 1);
    CHECK(lstLost[0].contains(QStringLiteral("1000")));
    // 20261102 ZJH 不要清单也照换
    CHECK(legacyPcLinkBvChannelToPcLink(bv, nullptr) == out);

    // 20261102 ZJH 不是 BV 口径的原样交回、不点名：别的协议、大小写不对的、protocol 不是对象的
    lstLost.clear();
    for (const QJsonObject& ch : {otherChannel(QStringLiteral("kv"), QStringLiteral("pcLink")), otherChannel(QStringLiteral("mb"), QStringLiteral("modbusTcp")),
                                  otherChannel(QStringLiteral("x"), QStringLiteral("PcLinkBv")),
                                  QJsonObject{{QStringLiteral("name"), QStringLiteral("y")}, {QStringLiteral("protocol"), QStringLiteral("pcLinkBv")}}}) {
        INFO(QJsonDocument(ch).toJson(QJsonDocument::Compact).toStdString());
        CHECK_FALSE(isLegacyPcLinkBvChannel(ch));
        CHECK(legacyPcLinkBvChannelToPcLink(ch, &lstLost) == ch);
    }
    CHECK(lstLost.isEmpty());
}

TEST_CASE("K3 legacy comm: upgrading a solution converts only pcLinkBv channels, marks it dirty and warns once naming them; a second pass does nothing") {
    Solution sol = Solution::makeEmpty(QStringLiteral("老方案"));
    // 20261102 ZJH kv1 三项都不一样；kv2 设置与普通口径对得上；其余协议、一个不是对象的项都不该动
    const QJsonObject kv2 = withProtocol(bvChannel(QStringLiteral("kv2")), QJsonObject{{QStringLiteral("type"), QStringLiteral("pcLinkBv")}, {QStringLiteral("maxWords"), 64}});
    const QJsonArray arr{otherChannel(QStringLiteral("mb"), QStringLiteral("modbusTcp")), bvChannel(QStringLiteral("kv1")), otherChannel(QStringLiteral("mc"), QStringLiteral("mc3e")),
                         kv2, otherChannel(QStringLiteral("arm"), QStringLiteral("text")), 42};
    sol.comm = QJsonObject{{QStringLiteral("channels"), arr}, {QStringLiteral("future"), 1}};   // 20261102 ZJH comm 段的未知键也原样留
    sol.clearDirty();
    QStringList lstWarn{QStringLiteral("前面别人的告警")};   // 20261102 ZJH 只追加，不清别人的
    CHECK(upgradeLegacyPcLinkBv(&sol, &lstWarn) == 2);
    CHECK(sol.isDirty());   // 20261102 ZJH 存盘把 pcLink 写回去
    const QJsonArray after = sol.comm.value(QStringLiteral("channels")).toArray();
    REQUIRE(after.size() == arr.size());
    for (const int i : {0, 2, 4, 5}) {   // 20261102 ZJH 别的协议、不是对象的项一字不动
        INFO(i);
        CHECK(after.at(i) == arr.at(i));
    }
    CHECK(after.at(1).toObject() == legacyPcLinkBvChannelToPcLink(bvChannel(QStringLiteral("kv1")), nullptr));
    CHECK(after.at(3).toObject().value(QStringLiteral("protocol")).toObject().value(QStringLiteral("type")).toString() == QStringLiteral("pcLink"));
    CHECK(sol.comm.value(QStringLiteral("future")).toInt() == 1);
    // 20261102 ZJH 告警只多一句：点名两条通道；没带过去的设置只点 kv1 的
    REQUIRE(lstWarn.size() == 2);
    CHECK(lstWarn[0] == QStringLiteral("前面别人的告警"));
    const std::string strWarn1 = lstWarn[1].toStdString();   // 20261102 ZJH 先拷出来：INFO 是惰性的，后面清了 lstWarn 再有断言失败时会越界取下标（Debug 断言弹框挂住整个进程）
    INFO(strWarn1);
    CHECK(lstWarn[1].contains(QStringLiteral("kv1")));
    CHECK(lstWarn[1].contains(QStringLiteral("kv2")));
    CHECK(lstWarn[1].contains(QStringLiteral("CRLF")));
    CHECK(lstWarn[1].contains(QStringLiteral("E1")));
    CHECK(lstWarn[1].contains(QStringLiteral("kv1（")));        // 20261102 ZJH kv1 带着它没带过去的设置
    CHECK_FALSE(lstWarn[1].contains(QStringLiteral("kv2（")));  // 20261102 ZJH kv2 没有可点的
    CHECK_FALSE(lstWarn[1].contains(QStringLiteral("mb")));
    CHECK_FALSE(lstWarn[1].contains(QStringLiteral("arm")));
    // 20261102 ZJH 再来一遍：没有可换的，不置脏、不告警
    sol.clearDirty();
    lstWarn.clear();
    CHECK(upgradeLegacyPcLinkBv(&sol, &lstWarn) == 0);
    CHECK_FALSE(sol.isDirty());
    CHECK(lstWarn.isEmpty());
    // 20261102 ZJH 空方案、没有 comm 段、channels 不是数组：什么都不做
    CHECK(upgradeLegacyPcLinkBv(nullptr, &lstWarn) == 0);
    Solution noComm = Solution::makeEmpty(QStringLiteral("没通信"));
    noComm.clearDirty();
    CHECK(upgradeLegacyPcLinkBv(&noComm, &lstWarn) == 0);
    CHECK_FALSE(noComm.isDirty());
    Solution badComm = Solution::makeEmpty(QStringLiteral("坏段"));
    badComm.comm = QJsonObject{{QStringLiteral("channels"), bvChannel(QStringLiteral("kv9"))}};   // 20261102 ZJH 不是数组（留给 CommConfig 报）
    badComm.clearDirty();
    CHECK(upgradeLegacyPcLinkBv(&badComm, &lstWarn) == 0);
    CHECK_FALSE(badComm.isDirty());
    CHECK(lstWarn.isEmpty());
    // 20261102 ZJH 不要告警也照换
    Solution quiet = Solution::makeEmpty(QStringLiteral("不要告警"));
    quiet.comm = QJsonObject{{QStringLiteral("channels"), QJsonArray{bvChannel(QStringLiteral("kv1"))}}};
    CHECK(upgradeLegacyPcLinkBv(&quiet, nullptr) == 1);
    CHECK(quiet.isDirty());
}

TEST_CASE("K3 legacy comm: loading a saved plain solution converts its pcLinkBv channel and says so once, from the main file and from the backup") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    ToolRegistry registry;   // 20261102 ZJH 空注册表：零工位用不到算子规格
    const QString strFlowDir = dir.path() + QStringLiteral("/flows");
    Solution sol = Solution::makeEmpty(QStringLiteral("老方案"));
    sol.comm = QJsonObject{{QStringLiteral("channels"), QJsonArray{otherChannel(QStringLiteral("mb"), QStringLiteral("modbusTcp")), bvChannel(QStringLiteral("kv1"))}}};
    QString strErr;
    // 20261102 ZJH ① 主文件
    const QString strPath = dir.path() + QStringLiteral("/old.json");
    REQUIRE_MESSAGE(sol.save(strPath, &strErr), strErr.toStdString());
    Solution out;
    QStringList lstWarn;
    REQUIRE_MESSAGE(loadSolutionFile(strPath, strFlowDir, registry, &out, &strErr, &lstWarn), strErr.toStdString());
    const QJsonArray arr = out.comm.value(QStringLiteral("channels")).toArray();
    REQUIRE(arr.size() == 2);
    CHECK(arr.at(0).toObject() == otherChannel(QStringLiteral("mb"), QStringLiteral("modbusTcp")));
    CHECK(arr.at(1).toObject().value(QStringLiteral("protocol")).toObject().value(QStringLiteral("type")).toString() == QStringLiteral("pcLink"));
    CHECK(out.isDirty());   // 20261102 ZJH 下次存盘写成 pcLink
    INFO(lstWarn.join(QLatin1Char('\n')).toStdString());
    CHECK(countMentions(lstWarn, QStringLiteral("kv1")) == 1);   // 20261102 ZJH 只告警一句
    // 20261102 ZJH 存回去再读：盘上已是 pcLink，不再告警
    REQUIRE_MESSAGE(out.save(strPath, &strErr), strErr.toStdString());
    Solution again;
    QStringList lstWarnAgain;
    REQUIRE_MESSAGE(loadSolutionFile(strPath, strFlowDir, registry, &again, &strErr, &lstWarnAgain), strErr.toStdString());
    CHECK(countMentions(lstWarnAgain, QStringLiteral("kv1")) == 0);
    CHECK(again.comm.value(QStringLiteral("channels")).toArray().at(1).toObject().value(QStringLiteral("protocol")).toObject().value(QStringLiteral("type")).toString()
          == QStringLiteral("pcLink"));

    // 20261102 ZJH ② 主文件坏了退备份：备份里还是 pcLinkBv，照样换、照样告警
    const QString strPath2 = dir.path() + QStringLiteral("/old2.json");
    REQUIRE_MESSAGE(sol.save(strPath2, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(sol.save(strPath2, &strErr), strErr.toStdString());   // 20261102 ZJH 第二次存：上一版留成 .bak
    {
        QFile f(strPath2);   // 20261102 ZJH 把主文件写坏
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("{ not json");
    }
    Solution fromBak;
    QStringList lstWarnBak;
    QStringList lstRecovered;   // 20261102 ZJH 给了 = 允许退备份
    REQUIRE_MESSAGE(loadSolutionFile(strPath2, strFlowDir, registry, &fromBak, &strErr, &lstWarnBak, &lstRecovered), strErr.toStdString());
    CHECK_FALSE(lstRecovered.isEmpty());   // 20261102 ZJH 确实走的备份
    CHECK(fromBak.comm.value(QStringLiteral("channels")).toArray().at(1).toObject().value(QStringLiteral("protocol")).toObject().value(QStringLiteral("type")).toString()
          == QStringLiteral("pcLink"));
    INFO(lstWarnBak.join(QLatin1Char('\n')).toStdString());
    CHECK(countMentions(lstWarnBak, QStringLiteral("kv1")) == 1);
}
