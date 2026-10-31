// 20260927 ZJH ① 结果落库与按条件存图：机器级落盘配置（config/storage.json）。判据——
//   ① 缺文件 = 缺省值（开箱即「只存 NG + 写库」），不是错；坏文件 = 缺省值 + 如实报错，不拒启动；
//   ② 越界钳位、认不出的枚举与格式退回缺省，每一处都有一句警告（不因一个键写错拒收整份）；
//   ③ 按工位覆盖只覆盖写了的键；覆盖里写坏的键整键丢掉，绝不悄悄变成缺省值还冒充用户覆盖；
//   ④ 写出再读回逐字相同；不认识的顶层键原样保留；
//   ⑤ 数据根目录：空 → <程序目录>/data，相对路径按程序目录解析，盘根拒绝；
//   ⑥ 摘要（审计「从 A 改成 B」用）带上每一处会影响现场的值；
//   ⑦ 20260927 ZJH 评审 v2（R19）：认得出哪些改动会让清理删得更多（对话框据此二次确认）。
#include "StorageConfig.h"
#include "Paths.h"
#include <doctest/doctest.h>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>

using namespace quartz::vision;

namespace {
StorageConfig parse(const char* pszJson, QStringList* pWarn = nullptr) {
    return StorageConfig::fromJson(QJsonDocument::fromJson(QByteArray(pszJson)).object(), pWarn);
}
}

TEST_CASE("落盘配置 ①: 缺文件用缺省、坏文件报错也用缺省") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    StorageConfig c;
    c.bEnabled = false;   // 20260927 ZJH 先弄脏，load 必须整份重置成缺省
    QString strErr;
    CHECK(StorageConfig::load(tmp.path() + QStringLiteral("/none.json"), &c, &strErr));
    CHECK(strErr.isEmpty());
    CHECK(c.bEnabled);
    CHECK(c.bRecords);
    CHECK(c.images.mode == ImageSaveMode::NgOnly);   // 开箱：只存 NG
    CHECK(c.images.strFormatNg == QStringLiteral("bmp"));
    CHECK(c.images.strFormatOk == QStringLiteral("jpeg"));
    CHECK(c.images.nJpegQuality == 90);
    CHECK(c.bIncludeSimulated);               // 20260927 ZJH 评审 v2（R1）：回放缺省也落盘（图进 images_replay）
    CHECK(c.nRecordDays == 30);               // 评审 v2（R3）
    CHECK(c.nInFlightPerCamera == 2);         // 评审 v2（R6）
    CHECK(c.disk.nNgKeepMinDays == 7);        // 评审 v2（R16）
    CHECK(c.disk.whenFull == DiskFullAction::Roll);

    const QString strBad = tmp.path() + QStringLiteral("/bad.json");
    QFile f(strBad);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write("{ \"enabled\": false, ");   // 半份 JSON
    f.close();
    c.bEnabled = false;
    CHECK_FALSE(StorageConfig::load(strBad, &c, &strErr));
    CHECK(strErr.contains(QStringLiteral("bad.json")));
    CHECK(c.bEnabled);   // 坏文件退回缺省（总开关开），而不是半份里的 false
}

TEST_CASE("落盘配置 ②: 越界钳位、认不出的退回缺省，都有警告") {
    QStringList lstWarn;
    const StorageConfig c = parse(R"({"inFlightPerCamera": 99, "recordDays": -5,
        "images": {"mode": "sometimes", "sampleEvery": 0, "jpegQuality": 150, "formatNg": "gif", "formatOk": "TIFF LZW"},
        "disk": {"maxGB": -1, "whenFull": "panic", "okDays": "seven"}})", &lstWarn);
    CHECK(c.nInFlightPerCamera == 16);
    CHECK(c.nRecordDays == 0);
    CHECK(c.images.mode == ImageSaveMode::NgOnly);       // 认不出 → 缺省
    CHECK(c.images.nSampleEvery == 1);
    CHECK(c.images.nJpegQuality == 100);
    CHECK(c.images.strFormatNg == QStringLiteral("bmp"));  // gif 不支持 → 缺省，绝不留一个写盘时才炸的格式名
    CHECK(c.images.strFormatOk == QStringLiteral("tiff lzw"));   // 大小写与空格归一
    CHECK(c.disk.dMaxGB == 0.0);
    CHECK(c.disk.whenFull == DiskFullAction::Roll);
    CHECK(c.disk.nOkDays == 7);                            // 不是数 → 保留缺省
    INFO(lstWarn.join(QStringLiteral("\n")).toStdString());
    CHECK(lstWarn.size() >= 8);
    const QString strAll = lstWarn.join(QStringLiteral("|"));
    CHECK(strAll.contains(QStringLiteral("sometimes")));
    CHECK(strAll.contains(QStringLiteral("gif")));
    CHECK(strAll.contains(QStringLiteral("panic")));
}

TEST_CASE("落盘配置 ③: 按工位覆盖只覆盖写了的键；写坏的整键丢掉") {
    QStringList lstWarn;
    const StorageConfig c = parse(R"({"images": {"mode": "ng", "formatOk": "jpeg", "jpegQuality": 80},
        "stations": {"工位1": {"mode": "all", "formatNg": "png"},
                     "工位2": {"mode": "bogus", "sampleEvery": "x", "jpegQuality": 300, "color": "red"},
                     "工位3": {}}})", &lstWarn);
    const ImagePolicy p1 = c.policyFor(QStringLiteral("工位1"));
    CHECK(p1.mode == ImageSaveMode::All);
    CHECK(p1.strFormatNg == QStringLiteral("png"));
    CHECK(p1.strFormatOk == QStringLiteral("jpeg"));   // 没写 → 跟随缺省
    CHECK(p1.nJpegQuality == 80);
    // 20260927 ZJH 工位2：mode 写坏丢掉 → 跟随缺省 ng；sampleEvery 不是数丢掉；jpegQuality 钳到 100 留下；color 不是策略键忽略
    const ImagePolicy p2 = c.policyFor(QStringLiteral("工位2"));
    CHECK(p2.mode == ImageSaveMode::NgOnly);
    CHECK(p2.nSampleEvery == 10);
    CHECK(p2.nJpegQuality == 100);
    REQUIRE(c.stationOverrides.contains(QStringLiteral("工位2")));
    const QJsonObject o2 = c.stationOverrides.value(QStringLiteral("工位2"));
    CHECK_FALSE(o2.contains(QStringLiteral("mode")));
    CHECK_FALSE(o2.contains(QStringLiteral("sampleEvery")));   // 绝不写成缺省值冒充用户覆盖
    CHECK_FALSE(o2.contains(QStringLiteral("color")));
    CHECK(o2.value(QStringLiteral("jpegQuality")).toInt() == 100);
    CHECK_FALSE(c.stationOverrides.contains(QStringLiteral("工位3")));   // 空覆盖不留
    // 20260927 ZJH 没有覆盖的工位 = 缺省段
    const ImagePolicy p9 = c.policyFor(QStringLiteral("没配过的工位"));
    CHECK(p9.mode == ImageSaveMode::NgOnly);
    CHECK(p9.nJpegQuality == 80);
    CHECK(lstWarn.join(QStringLiteral("|")).contains(QStringLiteral("color")));
}

TEST_CASE("落盘配置 ④: 写出再读回逐字相同，不认识的顶层键原样保留") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    StorageConfig c = parse(R"({"futureKey": {"a": 1}, "images": {"mode": "sample", "sampleEvery": 25, "sampleKeepNg": false},
        "stations": {"工位A": {"formatOk": "bmp"}}, "disk": {"whenFull": "stop", "maxGB": 12.5}})");
    c.strDataRoot = QStringLiteral("D:/QuartzData");
    const QString strPath = tmp.path() + QStringLiteral("/sub/storage.json");   // 父目录不存在也要建
    QString strErr;
    REQUIRE(c.save(strPath, &strErr));
    StorageConfig back;
    REQUIRE(StorageConfig::load(strPath, &back, &strErr));
    CHECK(back.toJson() == c.toJson());
    CHECK(back.extra.value(QStringLiteral("futureKey")).toObject().value(QStringLiteral("a")).toInt() == 1);
    CHECK(back.images.mode == ImageSaveMode::Sample);
    CHECK(back.images.nSampleEvery == 25);
    CHECK_FALSE(back.images.bSampleKeepNg);
    CHECK(back.disk.whenFull == DiskFullAction::Stop);
    CHECK(back.disk.dMaxGB == doctest::Approx(12.5));
    CHECK(back.policyFor(QStringLiteral("工位A")).strFormatOk == QStringLiteral("bmp"));
}

TEST_CASE("落盘配置 ⑤: 数据根目录的解析与盘根拒绝") {
    StorageConfig c;
    CHECK(c.resolvedDataRoot(QStringLiteral("E:/app")) == QStringLiteral("E:/app/data"));
    c.strDataRoot = QStringLiteral("rel/dir");
    CHECK(c.resolvedDataRoot(QStringLiteral("E:/app")) == QStringLiteral("E:/app/rel/dir"));
    c.strDataRoot = QStringLiteral("D:\\QuartzData\\");
    CHECK(c.resolvedDataRoot(QStringLiteral("E:/app")) == QStringLiteral("D:/QuartzData"));
    QString strErr;
    CHECK(StorageConfig::validateDataRoot(QStringLiteral("D:/QuartzData"), &strErr));
    CHECK_FALSE(StorageConfig::validateDataRoot(QStringLiteral("D:/"), &strErr));
    CHECK(strErr.contains(QStringLiteral("盘根")));
    CHECK_FALSE(StorageConfig::validateDataRoot(QString(), &strErr));
    // 20260927 ZJH 评审 v2（R22）：网络路径拒绝（WAL 不支持网络盘；多台机器共用一个根会互相删）
    CHECK_FALSE(StorageConfig::validateDataRoot(QStringLiteral("//server/share/quartz"), &strErr));
    CHECK(strErr.contains(QStringLiteral("网络")));

    // 20260927 ZJH 缺省文件位置跟着 Paths 的根走（用例改根隔离，绝不碰 exe 旁的真配置）
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    quartz::foundation::Paths::setRoot(tmp.path());
    CHECK(StorageConfig::defaultFilePath() == tmp.path() + QStringLiteral("/config/storage.json"));
    quartz::foundation::Paths::setRoot(QString());
}

TEST_CASE("落盘配置 ⑥: 摘要带上每一处会影响现场的值") {
    StorageConfig c = parse(R"({"images": {"mode": "sample", "sampleEvery": 20}, "stations": {"工位1": {"mode": "all"}},
        "disk": {"maxGB": 80, "minFreeGB": 30, "okDays": 3, "ngDays": 60, "whenFull": "stop"}, "includeSimulated": true})");
    CHECK(c.disk.nNgKeepMinDays == 7);
    const QString s = c.summary();
    INFO(s.toStdString());
    CHECK(s.contains(QStringLiteral("抽样")));
    CHECK(s.contains(QStringLiteral("每 20 件")));
    CHECK(s.contains(QStringLiteral("80")));
    CHECK(s.contains(QStringLiteral("30")));
    CHECK(s.contains(QStringLiteral("OK 留 3 天")));
    CHECK(s.contains(QStringLiteral("NG 留 60 天")));
    CHECK(s.contains(QStringLiteral("停止存图")));
    CHECK(s.contains(QStringLiteral("回放来源也落盘")));
    CHECK(s.contains(QStringLiteral("至少留 7 天")));
    CHECK(s.contains(QStringLiteral("工位 工位1：全部存")));
    c.bEnabled = false;
    CHECK(c.summary().contains(QStringLiteral("总开关关")));
}

TEST_CASE("落盘配置 ⑦: 认得出哪些改动会让清理删得更多") {
    StorageConfig a;
    a.disk.nOkDays = 7;
    a.disk.nNgDays = 30;
    a.disk.nNgKeepMinDays = 7;
    a.disk.dMaxGB = 50;
    a.disk.dMinFreeGB = 20;
    a.disk.whenFull = DiskFullAction::Stop;
    a.nRecordDays = 30;
    CHECK(StorageConfig::moreAggressiveChanges(a, a).isEmpty());
    StorageConfig b = a;
    b.disk.nOkDays = 3;          // 缩短
    b.disk.nNgDays = 0;          // 改成不按天删：更宽松，不算
    b.disk.nNgKeepMinDays = 2;   // 保底调低
    b.disk.dMaxGB = 80;          // 调大：更宽松，不算
    b.disk.dMinFreeGB = 50;      // 调大最低剩余
    b.disk.whenFull = DiskFullAction::Roll;
    b.nRecordDays = 7;
    const QStringList lst = StorageConfig::moreAggressiveChanges(a, b);
    INFO(lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst.size() == 5);
    const QString s = lst.join(QStringLiteral("|"));
    CHECK(s.contains(QStringLiteral("OK 图保留：7 天 → 3 天")));
    CHECK(s.contains(QStringLiteral("NG 至少留：7 → 2 天")));
    CHECK(s.contains(QStringLiteral("数据盘至少留：20 → 50 GB")));
    CHECK(s.contains(QStringLiteral("停止存图 → 滚动删最旧的")));
    CHECK(s.contains(QStringLiteral("记录保留：30 天 → 7 天")));
    CHECK_FALSE(s.contains(QStringLiteral("NG 图保留")));
    // 20260927 ZJH 从「不限 / 不按天删」改成有限：更激进
    StorageConfig c;
    c.disk.dMaxGB = 0;
    c.disk.nOkDays = 0;
    StorageConfig d = c;
    d.disk.dMaxGB = 100;
    d.disk.nOkDays = 30;
    CHECK(StorageConfig::moreAggressiveChanges(c, d).size() == 2);
}
