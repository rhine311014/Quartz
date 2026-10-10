// 20261010 ZJH Q1-3 引擎变量与标定存取（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §3.2、§3.3、裁定 Q1-g / Q1-h）的规格用例。
//
// 压舱的四条：
//   ① 往返逐位相同（目标 / 对象 Mark、补偿偏置、最近输出与残差、当前轴位；标定的 H / B / m / Q / φ）；
//   ② 坏文件不覆盖：读坏了按空变量起并告警，坏文件另存一份 .bad（现场能拿去查），下一次落盘写的是新文件；
//   ③ 非有限数拒绝落盘（JSON 存不下 NaN，静默变成 0 会让下一轮在错的位置上对位）；
//   ④ 线程安全：工位线程写、界面线程读快照，读到的永远是某一次 update 之后的完整状态。
#include <doctest/doctest.h>
#include "AsmCalibStore.h"   // 被测：标定存取
#include "AsmVars.h"         // 被测：引擎变量
#include <QDir>
#include <QFile>
#include <QJsonArray>      // 20261011 ZJH Q2a-T2：核对补偿表的落盘格式
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <atomic>
#include <cmath>
#include <limits>
#include <string>
#include <thread>

using namespace quartz::assembly;

namespace {

// 20261010 ZJH 一个有效 Mark
AsmMark mark(double dX, double dY, double dAngle) {
    AsmMark m;                                         // 20261010 ZJH 新 Mark
    m.bValid = true;                                   // 20261010 ZJH 有效
    m.dX = dX; m.dY = dY; m.dAngle = dAngle;           // 20261010 ZJH 像素与角度
    m.dScore = 0.93;                                   // 20261010 ZJH 分数
    m.axis = quartz::align::Axis3{1.25, -0.5, 0.125};  // 20261010 ZJH 拍照时轴位
    m.nTsMs = 1760000000123;                           // 20261010 ZJH 时刻
    m.strPosition = QStringLiteral("位置1");           // 20261010 ZJH 位置名
    return m;                                          // 20261010 ZJH 返回
}

// 20261010 ZJH 写一个文本文件（造坏文件用）
void writeText(const QString& strPath, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(strPath).absolutePath());   // 20261010 ZJH 目录
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(bytes);
}

}   // namespace

TEST_CASE("Q1-3 引擎变量: 文件不存在按空起、不告警；update 改了才算数、落盘后另一个实例读回逐位相同") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    AsmVarsStore store(dir.path() + QStringLiteral("/装配1"));
    QString strWarn;
    REQUIRE(store.load(QStringLiteral("品种1"), &strWarn));
    CHECK(strWarn.isEmpty());
    CHECK(store.product() == QStringLiteral("品种1"));
    CHECK(store.snapshot().mapTargets.isEmpty());
    const quint64 nRev0 = store.revision();
    store.update([](AsmVarsData& d) {
        d.mapTargets.insert(1, mark(100.125, 200.5, 0.75));
        d.mapObjects.insert(2, mark(-3.0, 4.0, -1.5));
        d.vecOffsetGroups[0] = quartz::align::OffsetEntry{0.01, -0.02, 0.3};
        d.bHasOutput = true;
        d.axisOutput = quartz::align::Axis3{10.5, -20.25, 0.0625};
        d.poseProduct = quartz::align::Pose{0.001, 0.002, 0.003};
        d.bHasResidual = true;
        d.poseResidual = quartz::align::Pose{0.0001, -0.0002, 0.0003};
        d.axisCurrent = quartz::align::Axis3{1.0, 2.0, 3.0};
    });
    CHECK(store.revision() > nRev0);
    QString strErr;
    REQUIRE_MESSAGE(store.save(&strErr), strErr.toStdString());
    CHECK(QFile::exists(store.filePath()));
    CHECK(store.filePath().endsWith(QStringLiteral("/装配1/品种1.vars.json")));
    AsmVarsStore again(dir.path() + QStringLiteral("/装配1"));
    REQUIRE(again.load(QStringLiteral("品种1"), &strWarn));
    CHECK(strWarn.isEmpty());
    const AsmVarsData d = again.snapshot();
    REQUIRE(d.mapTargets.contains(1));
    CHECK(d.mapTargets.value(1).dX == 100.125);
    CHECK(d.mapTargets.value(1).dY == 200.5);
    CHECK(d.mapTargets.value(1).dAngle == 0.75);
    CHECK(d.mapTargets.value(1).dScore == 0.93);
    CHECK(d.mapTargets.value(1).axis.dX == 1.25);
    CHECK(d.mapTargets.value(1).axis.dD == 0.125);
    CHECK(d.mapTargets.value(1).nTsMs == 1760000000123);
    CHECK(d.mapTargets.value(1).strPosition == QStringLiteral("位置1"));
    CHECK(d.mapTargets.value(1).bValid);
    REQUIRE(d.mapObjects.contains(2));
    CHECK(d.mapObjects.value(2).dAngle == -1.5);
    CHECK(d.vecOffsetGroups[0].dY == -0.02);
    CHECK(d.vecOffsetGroups[0].dD == 0.3);
    CHECK(d.bHasOutput);
    CHECK(d.axisOutput.dY == -20.25);
    CHECK(d.poseProduct.dDeg == 0.003);
    CHECK(d.bHasResidual);
    CHECK(d.poseResidual.dY == -0.0002);
    CHECK(d.axisCurrent.dD == 3.0);
}

TEST_CASE("Q1-3 引擎变量: 切品种两份互不影响") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    AsmVarsStore store(dir.path() + QStringLiteral("/装配1"));
    QString strWarn, strErr;
    REQUIRE(store.load(QStringLiteral("A"), &strWarn));
    store.update([](AsmVarsData& d) { d.vecOffsetGroups[0].dX = 1.0; });
    REQUIRE(store.save(&strErr));
    REQUIRE(store.load(QStringLiteral("B"), &strWarn));
    CHECK(store.snapshot().vecOffsetGroups[0].dX == 0.0);   // 20261010 ZJH B 是新品种：空
    store.update([](AsmVarsData& d) { d.vecOffsetGroups[0].dX = 2.0; });
    REQUIRE(store.save(&strErr));
    REQUIRE(store.load(QStringLiteral("A"), &strWarn));
    CHECK(store.snapshot().vecOffsetGroups[0].dX == 1.0);   // 20261010 ZJH 回到 A：A 的值
}

TEST_CASE("Q1-3 引擎变量: 坏文件按空起并告警，原文件另存 .bad，之后落盘写新文件") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strDir = dir.path() + QStringLiteral("/装配1");
    writeText(strDir + QStringLiteral("/品种1.vars.json"), QByteArray("{not json"));
    AsmVarsStore store(strDir);
    QString strWarn;
    CHECK(store.load(QStringLiteral("品种1"), &strWarn));   // 20261010 ZJH 读坏不算失败：按空起，工位照常能用
    CHECK_FALSE(strWarn.isEmpty());
    CHECK(store.snapshot().mapTargets.isEmpty());
    REQUIRE(QFile::exists(strDir + QStringLiteral("/品种1.vars.json.bad")));
    QFile bad(strDir + QStringLiteral("/品种1.vars.json.bad"));
    REQUIRE(bad.open(QIODevice::ReadOnly));
    CHECK(bad.readAll() == QByteArray("{not json"));   // 20261010 ZJH 坏内容原样留着
    QString strErr;
    REQUIRE(store.save(&strErr));
    AsmVarsStore again(strDir);
    REQUIRE(again.load(QStringLiteral("品种1"), &strWarn));
    CHECK(strWarn.isEmpty());   // 20261010 ZJH 新文件是好的
}

TEST_CASE("Q1-3 引擎变量: 字段类型不对也算坏文件（告警、按空起），不是静默取 0") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strDir = dir.path() + QStringLiteral("/装配1");
    writeText(strDir + QStringLiteral("/品种1.vars.json"), QByteArray(R"({"version":1,"targets":{"1":{"valid":true,"x":"abc","y":1}}})"));
    AsmVarsStore store(strDir);
    QString strWarn;
    CHECK(store.load(QStringLiteral("品种1"), &strWarn));
    CHECK_FALSE(strWarn.isEmpty());
    CHECK(store.snapshot().mapTargets.isEmpty());
}

TEST_CASE("Q1-3 引擎变量: 有非有限数拒绝落盘并点名，文件不动") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    AsmVarsStore store(dir.path() + QStringLiteral("/装配1"));
    QString strWarn, strErr;
    REQUIRE(store.load(QStringLiteral("品种1"), &strWarn));
    store.update([](AsmVarsData& d) { d.mapObjects.insert(3, mark(1.0, 2.0, 0.0)); });
    REQUIRE(store.save(&strErr));
    QFile f0(store.filePath());
    REQUIRE(f0.open(QIODevice::ReadOnly));
    const QByteArray before = f0.readAll();
    f0.close();
    store.update([](AsmVarsData& d) { d.mapObjects[3].dX = std::numeric_limits<double>::quiet_NaN(); });
    CHECK_FALSE(store.save(&strErr));
    CHECK(strErr.contains(QStringLiteral("objects")));
    QFile f1(store.filePath());
    REQUIRE(f1.open(QIODevice::ReadOnly));
    CHECK(f1.readAll() == before);
}

TEST_CASE("Q1-3 引擎变量: 品种名里有文件名非法字符时换成下划线，仍是一品种一文件") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    AsmVarsStore store(dir.path() + QStringLiteral("/装配1"));
    QString strWarn, strErr;
    REQUIRE(store.load(QStringLiteral("A/B:C"), &strWarn));
    REQUIRE(store.save(&strErr));
    CHECK(store.filePath().endsWith(QStringLiteral("/A_B_C.vars.json")));
    CHECK(QFile::exists(store.filePath()));
}

TEST_CASE("Q1-3 引擎变量: 两线程各 1000 次 update / snapshot，快照永远是完整的一次改动") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    AsmVarsStore store(dir.path() + QStringLiteral("/装配1"));
    QString strWarn;
    REQUIRE(store.load(QStringLiteral("品种1"), &strWarn));
    std::atomic<int> nTorn{0};   // 20261010 ZJH 读到半套状态的次数
    std::thread writer([&store] {
        for (int i = 1; i <= 1000; ++i) {
            // 20261010 ZJH 一次改动同时改 X 与 Y：快照里两者必须相等
            store.update([i](AsmVarsData& d) { d.axisCurrent.dX = i; d.axisCurrent.dY = i; });
        }
    });
    std::thread reader([&store, &nTorn] {
        for (int i = 0; i < 1000; ++i) {
            const AsmVarsData d = store.snapshot();   // 20261010 ZJH 快照
            if (d.axisCurrent.dX != d.axisCurrent.dY) nTorn.fetch_add(1);
        }
    });
    writer.join();
    reader.join();
    CHECK(nTorn.load() == 0);
    CHECK(store.snapshot().axisCurrent.dX == 1000.0);
}

TEST_CASE("Q2a-T2 引擎变量: 25 组补偿 + 基础补偿 + 目标补偿往返逐位；文件是 version 2、offsetGroups 25 组；越界组号取零") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    AsmVarsStore store(dir.path() + QStringLiteral("/装配1"));
    QString strWarn, strErr;
    REQUIRE(store.load(QStringLiteral("品种1"), &strWarn));
    REQUIRE(store.snapshot().vecOffsetGroups.size() == kAsmOffsetGroups);   // 20261011 ZJH 新起就是 25 组全零
    store.update([](AsmVarsData& d) {
        d.vecOffsetGroups[0] = quartz::align::OffsetEntry{0.01, -0.02, 0.3};
        d.vecOffsetGroups[24] = quartz::align::OffsetEntry{-0.5, 0.25, -0.125};
        d.baseOffset = quartz::align::OffsetEntry{0.001, 0.002, 0.003};
        d.targetOffset = quartz::align::OffsetEntry{0.04, -0.06, 0.0};
    });
    REQUIRE_MESSAGE(store.save(&strErr), strErr.toStdString());
    QFile f(store.filePath());
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    CHECK(o.value(QStringLiteral("version")).toInt() == 2);
    CHECK(o.value(QStringLiteral("offsetGroups")).toArray().size() == kAsmOffsetGroups);
    CHECK_FALSE(o.contains(QStringLiteral("offset")));   // 20261011 ZJH 旧键不再写
    AsmVarsStore again(dir.path() + QStringLiteral("/装配1"));
    REQUIRE(again.load(QStringLiteral("品种1"), &strWarn));
    CHECK(strWarn.isEmpty());
    const AsmVarsData d = again.snapshot();
    REQUIRE(d.vecOffsetGroups.size() == kAsmOffsetGroups);
    CHECK(d.vecOffsetGroups[0].dX == 0.01);
    CHECK(d.vecOffsetGroups[24].dX == -0.5);
    CHECK(d.vecOffsetGroups[24].dD == -0.125);
    CHECK(d.vecOffsetGroups[5].dX == 0.0);
    CHECK(d.baseOffset.dD == 0.003);
    CHECK(d.targetOffset.dY == -0.06);
    CHECK(d.offsetGroup(24).dY == 0.25);
    CHECK(d.offsetGroup(25).dX == 0.0);    // 20261011 ZJH 越界：零补偿
    CHECK(d.offsetGroup(-1).dX == 0.0);
}

TEST_CASE("Q2a-T2 引擎变量: 读 Q1 的旧文件（只有一份 offset）→ 当第 0 组，其余 24 组为零、不告警") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strDir = dir.path() + QStringLiteral("/装配1");
    writeText(strDir + QStringLiteral("/品种1.vars.json"),
              QByteArray(R"({"version":1,"targets":{},"objects":{},"offset":{"x":0.01,"y":-0.02,"d":0.3},"output":{"has":false},"residual":{"has":false}})"));
    AsmVarsStore store(strDir);
    QString strWarn;
    REQUIRE(store.load(QStringLiteral("品种1"), &strWarn));
    CHECK(strWarn.isEmpty());
    const AsmVarsData d = store.snapshot();
    REQUIRE(d.vecOffsetGroups.size() == kAsmOffsetGroups);
    CHECK(d.vecOffsetGroups[0].dX == 0.01);
    CHECK(d.vecOffsetGroups[0].dY == -0.02);
    CHECK(d.vecOffsetGroups[0].dD == 0.3);
    CHECK(d.vecOffsetGroups[1].dX == 0.0);
    CHECK_FALSE(d.extra.contains(QStringLiteral("offset")));   // 20261011 ZJH 旧键认得，不进 extra（下次落盘不写回）
}

TEST_CASE("Q1-3 标定: 按位置存取、往返逐位相同（H / B / m / Q / φ / 有效）；没有的位置取不到") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFile = dir.path() + QStringLiteral("/装配1/calib.json");
    AsmCalibStore store(strFile);
    QString strWarn, strErr;
    REQUIRE(store.load(&strWarn));
    CHECK(strWarn.isEmpty());
    quartz::align::CalibInfo info;   // 20261010 ZJH 一份带非平凡值的标定
    info.h.arrH = {0.0099998, -0.000123, 0.0, 0.000123, 0.0099998, 0.0, 1e-9, -2e-9, 1.0};
    info.vBenchPlatform = quartz::align::Vec2{-11.769328, 3.252968};
    info.vBenchImage = quartz::align::Vec2{1224.5, 1024.25};
    info.axisBench = quartz::align::Axis3{0.1, -0.2, 0.3};
    info.dImageToPlatformDeg = 0.7046;
    info.bValid = true;
    store.setCalib(QStringLiteral("位置1"), info);
    REQUIRE_MESSAGE(store.save(&strErr), strErr.toStdString());
    AsmCalibStore again(strFile);
    REQUIRE(again.load(&strWarn));
    quartz::align::CalibInfo got;
    REQUIRE(again.calib(QStringLiteral("位置1"), &got));
    for (int i = 0; i < 9; ++i) CHECK(got.h.arrH[static_cast<std::size_t>(i)] == info.h.arrH[static_cast<std::size_t>(i)]);
    CHECK(got.vBenchPlatform.dX == info.vBenchPlatform.dX);
    CHECK(got.vBenchPlatform.dY == info.vBenchPlatform.dY);
    CHECK(got.vBenchImage.dX == info.vBenchImage.dX);
    CHECK(got.vBenchImage.dY == info.vBenchImage.dY);
    CHECK(got.axisBench.dX == info.axisBench.dX);
    CHECK(got.axisBench.dD == info.axisBench.dD);
    CHECK(got.dImageToPlatformDeg == info.dImageToPlatformDeg);
    CHECK(got.bValid);
    CHECK_FALSE(again.calib(QStringLiteral("位置2"), &got));
    CHECK(again.positions() == QStringList{QStringLiteral("位置1")});
}

TEST_CASE("Q1-3 标定: 坏文件按空起并告警，原文件另存 .bad") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFile = dir.path() + QStringLiteral("/装配1/calib.json");
    writeText(strFile, QByteArray("[1,2"));
    AsmCalibStore store(strFile);
    QString strWarn;
    CHECK(store.load(&strWarn));
    CHECK_FALSE(strWarn.isEmpty());
    CHECK(QFile::exists(strFile + QStringLiteral(".bad")));
    quartz::align::CalibInfo got;
    CHECK_FALSE(store.calib(QStringLiteral("位置1"), &got));
}
