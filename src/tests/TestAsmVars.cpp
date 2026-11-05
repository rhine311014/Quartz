// 20261010 ZJH Q1-3 引擎变量与标定存取（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §3.2、§3.3、裁定 Q1-g / Q1-h）的规格用例。
//
// 压舱的四条：
//   ① 往返逐位相同（目标 / 对象 Mark、补偿偏置、最近输出与残差、当前轴位；标定的 H / B / m / Q / φ）；
//   ② 坏文件不覆盖：读坏了按空变量起并告警，坏文件另存一份 .bad（现场能拿去查），下一次落盘写的是新文件；
//   ③ 非有限数拒绝落盘（JSON 存不下 NaN，静默变成 0 会让下一轮在错的位置上对位）；
//   ④ 线程安全：工位线程写、界面线程读快照，读到的永远是某一次 update 之后的完整状态。
// 20261011 ZJH Q2a-T4 标定存储 v2：键「相机/用途」，位置改名 / 互换名字不丢不串；Q1 的 version 1 按工位定义迁移，运行时打开即落盘 v2
#include <doctest/doctest.h>
#include "AsmCalibStore.h"   // 被测：标定存取
#include "AsmRuntime.h"      // 20261011 ZJH Q2a-T4：打开时迁移旧标定
#include "AsmStepCore.h"     // 20261011 ZJH Q2a-T4：计算输入按位置的相机与用途取标定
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
    AsmVarsStore store(asmLegacyProductVarsFile(dir.path() + QStringLiteral("/装配1"), QStringLiteral("品种1")), QString());
    QString strWarn;
    REQUIRE(store.load(&strWarn));
    CHECK(strWarn.isEmpty());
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
    AsmVarsStore again(asmLegacyProductVarsFile(dir.path() + QStringLiteral("/装配1"), QStringLiteral("品种1")), QString());
    REQUIRE(again.load(&strWarn));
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

// 20261102 ZJH 第 2 刀 P2（U1）：原来是「切品种两份互不影响」——不再切品种，改成两个文件（两份配方）各管各的
TEST_CASE("Q1-3 引擎变量: 两份文件（两份配方）互不影响") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    AsmVarsStore a(asmRecipeVarsFile(dir.path(), QStringLiteral("assets/A"), QStringLiteral("装配1")), QStringLiteral("assets/A"));
    AsmVarsStore b(asmRecipeVarsFile(dir.path(), QStringLiteral("assets/B"), QStringLiteral("装配1")), QStringLiteral("assets/B"));
    QString strWarn, strErr;
    REQUIRE(a.load(&strWarn));
    a.update([](AsmVarsData& d) { d.vecOffsetGroups[0].dX = 1.0; });
    REQUIRE(a.save(&strErr));
    REQUIRE(b.load(&strWarn));
    CHECK(b.snapshot().vecOffsetGroups[0].dX == 0.0);   // 20261010 ZJH B 是新的：空
    b.update([](AsmVarsData& d) { d.vecOffsetGroups[0].dX = 2.0; });
    REQUIRE(b.save(&strErr));
    AsmVarsStore again(a.filePath(), a.owner());
    REQUIRE(again.load(&strWarn));
    CHECK(again.snapshot().vecOffsetGroups[0].dX == 1.0);   // 20261010 ZJH A 的值
    CHECK_FALSE(a.updateForOwner(QStringLiteral("assets/B"), [](AsmVarsData& d) { d.vecOffsetGroups[0].dX = 9.0; }));   // 20261102 ZJH owner 对不上：不改
    CHECK(a.snapshot().vecOffsetGroups[0].dX == 1.0);
    CHECK(a.updateForOwner(QStringLiteral("assets/A"), [](AsmVarsData& d) { d.vecOffsetGroups[0].dX = 3.0; }));
    CHECK(a.snapshot().vecOffsetGroups[0].dX == 3.0);
}

TEST_CASE("Q1-3 引擎变量: 坏文件按空起并告警，原文件另存 .bad，之后落盘写新文件") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strDir = dir.path() + QStringLiteral("/装配1");
    writeText(strDir + QStringLiteral("/品种1.vars.json"), QByteArray("{not json"));
    AsmVarsStore store(asmLegacyProductVarsFile(strDir, QStringLiteral("品种1")), QString());
    QString strWarn;
    CHECK(store.load(&strWarn));   // 20261010 ZJH 读坏不算失败：按空起，工位照常能用
    CHECK_FALSE(strWarn.isEmpty());
    CHECK(store.snapshot().mapTargets.isEmpty());
    REQUIRE(QFile::exists(strDir + QStringLiteral("/品种1.vars.json.bad")));
    QFile bad(strDir + QStringLiteral("/品种1.vars.json.bad"));
    REQUIRE(bad.open(QIODevice::ReadOnly));
    CHECK(bad.readAll() == QByteArray("{not json"));   // 20261010 ZJH 坏内容原样留着
    QString strErr;
    REQUIRE(store.save(&strErr));
    AsmVarsStore again(asmLegacyProductVarsFile(strDir, QStringLiteral("品种1")), QString());
    REQUIRE(again.load(&strWarn));
    CHECK(strWarn.isEmpty());   // 20261010 ZJH 新文件是好的
}

TEST_CASE("Q1-3 引擎变量: 字段类型不对也算坏文件（告警、按空起），不是静默取 0") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strDir = dir.path() + QStringLiteral("/装配1");
    writeText(strDir + QStringLiteral("/品种1.vars.json"), QByteArray(R"({"version":1,"targets":{"1":{"valid":true,"x":"abc","y":1}}})"));
    AsmVarsStore store(asmLegacyProductVarsFile(strDir, QStringLiteral("品种1")), QString());
    QString strWarn;
    CHECK(store.load(&strWarn));
    CHECK_FALSE(strWarn.isEmpty());
    CHECK(store.snapshot().mapTargets.isEmpty());
}

TEST_CASE("Q1-3 引擎变量: 有非有限数拒绝落盘并点名，文件不动") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    AsmVarsStore store(asmLegacyProductVarsFile(dir.path() + QStringLiteral("/装配1"), QStringLiteral("品种1")), QString());
    QString strWarn, strErr;
    REQUIRE(store.load(&strWarn));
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

// 20261102 ZJH 第 2 刀 P2（U1）：品种名只在迁移时用来找旧文件——非法字符换下划线的拼法照旧（与原来一品种一文件逐字相同）
TEST_CASE("Q1-3 引擎变量: 旧的按品种文件名里非法字符换成下划线（迁移按它找）；新文件按工位安全名放在配方的资产目录下") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    CHECK(asmLegacyProductVarsFile(dir.path() + QStringLiteral("/装配1"), QStringLiteral("A/B:C")) == dir.path() + QStringLiteral("/装配1/A_B_C.vars.json"));
    CHECK(asmLegacyProductVarsFile(dir.path(), QStringLiteral("  ")) == dir.path() + QStringLiteral("/_.vars.json"));   // 20261102 ZJH 空名兜底
    CHECK(asmRecipeVarsFile(dir.path(), QStringLiteral("assets/φ8"), QStringLiteral("装配:1")) == dir.path() + QStringLiteral("/assets/φ8/assembly/装配：1/vars.json"));   // 20261102 ZJH 工位名换全角
    AsmVarsStore store(asmRecipeVarsFile(dir.path(), QStringLiteral("assets/φ8"), QStringLiteral("装配:1")), QStringLiteral("assets/φ8"));
    QString strWarn, strErr;
    REQUIRE(store.load(&strWarn));
    REQUIRE(store.save(&strErr));   // 20261102 ZJH 目录不在也写得进去（原子写会建目录）
    CHECK(QFile::exists(store.filePath()));
}

TEST_CASE("Q1-3 引擎变量: 两线程各 1000 次 update / snapshot，快照永远是完整的一次改动") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    AsmVarsStore store(asmLegacyProductVarsFile(dir.path() + QStringLiteral("/装配1"), QStringLiteral("品种1")), QString());
    QString strWarn;
    REQUIRE(store.load(&strWarn));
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
    AsmVarsStore store(asmLegacyProductVarsFile(dir.path() + QStringLiteral("/装配1"), QStringLiteral("品种1")), QString());
    QString strWarn, strErr;
    REQUIRE(store.load(&strWarn));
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
    AsmVarsStore again(asmLegacyProductVarsFile(dir.path() + QStringLiteral("/装配1"), QStringLiteral("品种1")), QString());
    REQUIRE(again.load(&strWarn));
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
    AsmVarsStore store(asmLegacyProductVarsFile(strDir, QStringLiteral("品种1")), QString());
    QString strWarn;
    REQUIRE(store.load(&strWarn));
    CHECK(strWarn.isEmpty());
    const AsmVarsData d = store.snapshot();
    REQUIRE(d.vecOffsetGroups.size() == kAsmOffsetGroups);
    CHECK(d.vecOffsetGroups[0].dX == 0.01);
    CHECK(d.vecOffsetGroups[0].dY == -0.02);
    CHECK(d.vecOffsetGroups[0].dD == 0.3);
    CHECK(d.vecOffsetGroups[1].dX == 0.0);
    CHECK_FALSE(d.extra.contains(QStringLiteral("offset")));   // 20261011 ZJH 旧键认得，不进 extra（下次落盘不写回）
}

// ---------------------------------------------------------------------------
// 20261011 ZJH Q2a-T4 标定存储 v2（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §4.1、裁定 Q2a-3）：
// 键「相机/用途」；每份另存走位像点、求精量、走位轴位、逐点残差、最大残差、时刻、来源位置；Q1 的 version 1（按位置名）按工位定义迁移
// ---------------------------------------------------------------------------
namespace {

// 20261011 ZJH 一份各字段都不是缺省值的标定（dSeed 区分不同的几份；往返才照得出漏存的字段）
quartz::align::CalibInfo sampleCalib(double dSeed) {
    quartz::align::CalibInfo info;   // 20261011 ZJH 结果
    info.h.arrH = {0.0099998 + dSeed, -0.000123, 0.0, 0.000123, 0.0099998, 0.0, 1e-9, -2e-9, 1.0};
    info.vBenchPlatform = quartz::align::Vec2{-11.769328 + dSeed, 3.252968};
    info.vBenchImage = quartz::align::Vec2{1224.5, 1024.25 + dSeed};
    info.axisBench = quartz::align::Axis3{0.1, -0.2, 0.3 + dSeed};
    info.dImageToPlatformDeg = 0.7046 + dSeed;
    info.bValid = true;
    // 20261011 ZJH 12 个走位像点：逐个不同
    for (std::size_t i = 0; i < info.arrObjectImg.size(); ++i) {
        info.arrObjectImg[i] = quartz::align::Vec2{100.0 + 10.125 * static_cast<double>(i) + dSeed, 200.0 - 3.0625 * static_cast<double>(i)};
    }
    info.vRefineOffset = quartz::align::Vec2{0.0012 + dSeed, -0.0034};   // 20261011 ZJH 求精增量
    return info;   // 20261011 ZJH 返回
}

// 20261011 ZJH 一份附带信息（12 个走位轴位与逐点残差）
AsmCalibExtra sampleExtra() {
    AsmCalibExtra e;   // 20261011 ZJH 结果
    for (int i = 0; i < quartz::align::kCalibMovePointCount; ++i) {
        e.vecAxes.push_back(quartz::align::Axis3{0.2 * i, -0.1 * i, 0.05 * i});   // 20261011 ZJH 走位轴位
        e.vecResidual.push_back(0.0001 * (i + 1));                                 // 20261011 ZJH 残差
    }
    e.dMaxResidual = 0.0012;              // 20261011 ZJH 最大残差
    e.nTsMs = 1760000000456;              // 20261011 ZJH 标定时刻
    e.strPosition = QStringLiteral("对象1");   // 20261011 ZJH 用哪个位置标的
    return e;   // 20261011 ZJH 返回
}

// 20261011 ZJH 两份标定逐位相同（存的字段全比；JSON 往返 double 不损精度，所以用 ==）
void checkSameCalib(const quartz::align::CalibInfo& got, const quartz::align::CalibInfo& want) {
    for (std::size_t i = 0; i < 9; ++i) CHECK(got.h.arrH[i] == want.h.arrH[i]);
    CHECK(got.vBenchPlatform.dX == want.vBenchPlatform.dX);
    CHECK(got.vBenchPlatform.dY == want.vBenchPlatform.dY);
    CHECK(got.vBenchImage.dX == want.vBenchImage.dX);
    CHECK(got.vBenchImage.dY == want.vBenchImage.dY);
    CHECK(got.axisBench.dX == want.axisBench.dX);
    CHECK(got.axisBench.dY == want.axisBench.dY);
    CHECK(got.axisBench.dD == want.axisBench.dD);
    CHECK(got.dImageToPlatformDeg == want.dImageToPlatformDeg);
    CHECK(got.bValid == want.bValid);
    for (std::size_t i = 0; i < want.arrObjectImg.size(); ++i) {
        CHECK(got.arrObjectImg[i].dX == want.arrObjectImg[i].dX);
        CHECK(got.arrObjectImg[i].dY == want.arrObjectImg[i].dY);
    }
    CHECK(got.vRefineOffset.dX == want.vRefineOffset.dX);
    CHECK(got.vRefineOffset.dY == want.vRefineOffset.dY);
}

// 20261011 ZJH Q1 version 1 的一份（按位置名存，只有 H / B / m / Q / φ / 有效）
QJsonObject v1Entry(const quartz::align::CalibInfo& c) {
    QJsonObject o;   // 20261011 ZJH 结果
    QJsonArray h;    // 20261011 ZJH H 行主序
    for (double d : c.h.arrH) h.append(d);
    o.insert(QStringLiteral("h"), h);
    o.insert(QStringLiteral("B"), QJsonArray{c.vBenchPlatform.dX, c.vBenchPlatform.dY});
    o.insert(QStringLiteral("m"), QJsonArray{c.vBenchImage.dX, c.vBenchImage.dY});
    o.insert(QStringLiteral("Q"), QJsonArray{c.axisBench.dX, c.axisBench.dY, c.axisBench.dD});
    o.insert(QStringLiteral("phi"), c.dImageToPlatformDeg);
    o.insert(QStringLiteral("valid"), c.bValid);
    return o;   // 20261011 ZJH 返回
}

// 20261011 ZJH 写一份 Q1 的 version 1 标定文件
void writeV1(const QString& strFile, const QJsonObject& oPositions) {
    QJsonObject o;   // 20261011 ZJH 文件
    o.insert(QStringLiteral("version"), 1);
    o.insert(QStringLiteral("positions"), oPositions);
    writeText(strFile, QJsonDocument(o).toJson());
}

// 20261011 ZJH 读回文件的 JSON 对象（核对落盘格式）；读不到返回空对象
QJsonObject readJsonFile(const QString& strFile) {
    QFile f(strFile);   // 20261011 ZJH 文件
    if (!f.open(QIODevice::ReadOnly)) return QJsonObject();
    return QJsonDocument::fromJson(f.readAll()).object();
}

// 20261011 ZJH 一个拍照位置
AsmPosition position(const QString& strName, const QString& strCamera, AsmRole eRole, int nPoint) {
    AsmPosition p;   // 20261011 ZJH 结果
    p.strName = strName;
    p.strCamera = strCamera;
    p.eRole = eRole;
    p.nPoint = nPoint;
    p.strStation = QStringLiteral("装配1·") + strName;
    return p;   // 20261011 ZJH 返回
}

}   // namespace

TEST_CASE("Q2a-T4 标定: 按「相机/用途」存取，往返逐位相同（含走位像点、求精、走位轴位、残差、时刻、来源位置）；目标与对象各一份；文件是 version 2") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFile = dir.path() + QStringLiteral("/装配1/calib.json");
    AsmCalibStore store(strFile);
    QString strWarn, strErr;
    REQUIRE(store.load(&strWarn));
    CHECK(strWarn.isEmpty());
    const quartz::align::CalibInfo infoObj = sampleCalib(0.0);   // 20261011 ZJH 相机1 的对象标定
    const quartz::align::CalibInfo infoTar = sampleCalib(0.5);   // 20261011 ZJH 相机1 的目标标定（不同平面，值不同）
    const AsmCalibExtra extra = sampleExtra();
    store.setCalibFor(QStringLiteral("相机1"), AsmRole::Object, infoObj, extra);
    store.setCalibFor(QStringLiteral("相机1"), AsmRole::Target, infoTar);
    REQUIRE_MESSAGE(store.save(&strErr), strErr.toStdString());
    // 20261011 ZJH 落盘格式：version 2、calibs 按「相机/用途」，不再有按位置名的 positions
    const QJsonObject oFile = readJsonFile(strFile);
    CHECK(oFile.value(QStringLiteral("version")).toInt() == 2);
    CHECK_FALSE(oFile.contains(QStringLiteral("positions")));
    CHECK(oFile.value(QStringLiteral("calibs")).toObject().keys() == QStringList{QStringLiteral("相机1/object"), QStringLiteral("相机1/target")});
    // 20261011 ZJH 另一个实例读回
    AsmCalibStore again(strFile);
    REQUIRE(again.load(&strWarn));
    CHECK(strWarn.isEmpty());
    quartz::align::CalibInfo got;
    REQUIRE(again.calibFor(QStringLiteral("相机1"), AsmRole::Object, &got));
    checkSameCalib(got, infoObj);
    REQUIRE(again.calibFor(QStringLiteral("相机1"), AsmRole::Target, &got));
    checkSameCalib(got, infoTar);
    AsmCalibExtra gotExtra;
    REQUIRE(again.extraFor(QStringLiteral("相机1"), AsmRole::Object, &gotExtra));
    REQUIRE(gotExtra.vecAxes.size() == extra.vecAxes.size());
    for (int i = 0; i < extra.vecAxes.size(); ++i) {
        CHECK(gotExtra.vecAxes[i].dX == extra.vecAxes[i].dX);
        CHECK(gotExtra.vecAxes[i].dY == extra.vecAxes[i].dY);
        CHECK(gotExtra.vecAxes[i].dD == extra.vecAxes[i].dD);
    }
    CHECK(gotExtra.vecResidual == extra.vecResidual);
    CHECK(gotExtra.dMaxResidual == extra.dMaxResidual);
    CHECK(gotExtra.nTsMs == extra.nTsMs);
    CHECK(gotExtra.strPosition == extra.strPosition);
    // 20261011 ZJH 目标那份没给附带：有这一份、附带为空
    REQUIRE(again.extraFor(QStringLiteral("相机1"), AsmRole::Target, &gotExtra));
    CHECK(gotExtra.vecAxes.isEmpty());
    CHECK(gotExtra.nTsMs == 0);
    // 20261011 ZJH 没有的键取不到
    CHECK_FALSE(again.calibFor(QStringLiteral("相机2"), AsmRole::Object, &got));
    CHECK_FALSE(again.extraFor(QStringLiteral("相机2"), AsmRole::Object, &gotExtra));
    CHECK(again.keys() == QStringList{QStringLiteral("相机1/object"), QStringLiteral("相机1/target")});
    CHECK(AsmCalibStore::keyOf(QStringLiteral("相机1"), AsmRole::Object) == QStringLiteral("相机1/object"));
}

TEST_CASE("Q2a-T4 标定: 读 Q1 的 version 1 → 先放旧条目、按工位定义迁成「相机/用途」；迁完落盘写 version 2") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFile = dir.path() + QStringLiteral("/装配1/calib.json");
    const quartz::align::CalibInfo info1 = sampleCalib(0.0);   // 20261011 ZJH 位置1（相机1 对象）
    const quartz::align::CalibInfo info2 = sampleCalib(1.0);   // 20261011 ZJH 位置2（相机2 目标）
    QJsonObject oPos;
    oPos.insert(QStringLiteral("位置1"), v1Entry(info1));
    oPos.insert(QStringLiteral("位置2"), v1Entry(info2));
    writeV1(strFile, oPos);
    AsmCalibStore store(strFile);
    QString strWarn, strErr;
    REQUIRE(store.load(&strWarn));
    CHECK(strWarn.isEmpty());            // 20261011 ZJH 旧格式不是坏文件
    CHECK(store.legacyCount() == 2);     // 20261011 ZJH 两份旧条目等着迁
    quartz::align::CalibInfo got;
    CHECK_FALSE(store.calibFor(QStringLiteral("相机1"), AsmRole::Object, &got));   // 20261011 ZJH 没迁之前新键里没有
    AssemblyDef def;
    def.vecPositions = {position(QStringLiteral("位置1"), QStringLiteral("相机1"), AsmRole::Object, 1),
                        position(QStringLiteral("位置2"), QStringLiteral("相机2"), AsmRole::Target, 1)};
    QStringList lstWarn;
    CHECK(store.migrateLegacy(def, &lstWarn) == 2);
    CHECK(lstWarn.isEmpty());
    CHECK(store.legacyCount() == 0);
    REQUIRE(store.calibFor(QStringLiteral("相机1"), AsmRole::Object, &got));
    CHECK(got.h.arrH[0] == info1.h.arrH[0]);
    CHECK(got.vBenchPlatform.dX == info1.vBenchPlatform.dX);
    CHECK(got.dImageToPlatformDeg == info1.dImageToPlatformDeg);
    REQUIRE(store.calibFor(QStringLiteral("相机2"), AsmRole::Target, &got));
    CHECK(got.h.arrH[0] == info2.h.arrH[0]);
    CHECK(got.axisBench.dD == info2.axisBench.dD);
    AsmCalibExtra gotExtra;
    REQUIRE(store.extraFor(QStringLiteral("相机1"), AsmRole::Object, &gotExtra));
    CHECK(gotExtra.strPosition == QStringLiteral("位置1"));   // 20261011 ZJH 迁移记下来源位置
    // 20261011 ZJH 落盘：version 2，只有新键
    REQUIRE_MESSAGE(store.save(&strErr), strErr.toStdString());
    const QJsonObject oFile = readJsonFile(strFile);
    CHECK(oFile.value(QStringLiteral("version")).toInt() == 2);
    CHECK_FALSE(oFile.contains(QStringLiteral("positions")));
    CHECK(oFile.value(QStringLiteral("calibs")).toObject().keys() == QStringList{QStringLiteral("相机1/object"), QStringLiteral("相机2/target")});
}

TEST_CASE("Q2a-T4 标定: 迁移时位置不在定义里的丢掉、同一键两份不一样留位置表里靠前的那份，各告警一条；两份一样不告警") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFile = dir.path() + QStringLiteral("/装配1/calib.json");
    const quartz::align::CalibInfo infoA = sampleCalib(0.0);   // 20261011 ZJH 位置1
    const quartz::align::CalibInfo infoB = sampleCalib(2.0);   // 20261011 ZJH 位置3（与位置1 同属相机1/对象，值不同）
    const quartz::align::CalibInfo infoC = sampleCalib(3.0);   // 20261011 ZJH 位置4、位置5（同属相机2/对象，值相同）
    QJsonObject oPos;
    oPos.insert(QStringLiteral("位置1"), v1Entry(infoA));
    oPos.insert(QStringLiteral("位置3"), v1Entry(infoB));
    oPos.insert(QStringLiteral("位置4"), v1Entry(infoC));
    oPos.insert(QStringLiteral("位置5"), v1Entry(infoC));
    oPos.insert(QStringLiteral("位置9"), v1Entry(infoA));   // 20261011 ZJH 定义里没有
    writeV1(strFile, oPos);
    AsmCalibStore store(strFile);
    QString strWarn;
    REQUIRE(store.load(&strWarn));
    AssemblyDef def;
    // 20261011 ZJH 位置表里位置3 排在位置1 前面：「第一份」按位置表顺序，不按文件里的字母序
    def.vecPositions = {position(QStringLiteral("位置3"), QStringLiteral("相机1"), AsmRole::Object, 2),
                        position(QStringLiteral("位置1"), QStringLiteral("相机1"), AsmRole::Object, 1),
                        position(QStringLiteral("位置4"), QStringLiteral("相机2"), AsmRole::Object, 3),
                        position(QStringLiteral("位置5"), QStringLiteral("相机2"), AsmRole::Object, 4)};
    QStringList lstWarn;
    CHECK(store.migrateLegacy(def, &lstWarn) == 2);   // 20261011 ZJH 迁出两个键
    REQUIRE(lstWarn.size() == 2);
    const QString strAll = lstWarn.join(QLatin1Char('\n'));
    CHECK(strAll.contains(QStringLiteral("位置9")));   // 20261011 ZJH 丢掉的点名
    CHECK(strAll.contains(QStringLiteral("位置1")));   // 20261011 ZJH 冲突的点名（两个位置都点）
    CHECK(strAll.contains(QStringLiteral("位置3")));
    CHECK_FALSE(strAll.contains(QStringLiteral("位置5")));   // 20261011 ZJH 一样的不告警
    quartz::align::CalibInfo got;
    REQUIRE(store.calibFor(QStringLiteral("相机1"), AsmRole::Object, &got));
    CHECK(got.h.arrH[0] == infoB.h.arrH[0]);   // 20261011 ZJH 留位置表里靠前的位置3
    REQUIRE(store.calibFor(QStringLiteral("相机2"), AsmRole::Object, &got));
    CHECK(got.h.arrH[0] == infoC.h.arrH[0]);
    CHECK(store.legacyCount() == 0);
}

TEST_CASE("Q2a-T4 标定: 位置改名、两个位置互换名字，计算输入拿到的仍是各自相机的标定（Q1 M4）") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strData = dir.path() + QStringLiteral("/装配1");
    const quartz::align::CalibInfo info1 = sampleCalib(0.0);   // 20261011 ZJH 相机1
    const quartz::align::CalibInfo info2 = sampleCalib(1.0);   // 20261011 ZJH 相机2
    {
        AsmCalibStore store(strData + QStringLiteral("/calib.json"));
        QString strWarn, strErr;
        REQUIRE(store.load(&strWarn));
        for (AsmRole eRole : {AsmRole::Target, AsmRole::Object}) {
            store.setCalibFor(QStringLiteral("相机1"), eRole, info1);
            store.setCalibFor(QStringLiteral("相机2"), eRole, info2);
        }
        REQUIRE_MESSAGE(store.save(&strErr), strErr.toStdString());
    }
    // 20261011 ZJH 按一份定义开运行时、放好两点两侧的 Mark，取计算输入里第 k 点对象侧的标定
    auto calibsOf = [&](const QVector<AsmPosition>& vecPos, QVector<double>* pvecH0) {
        AssemblyDef def;
        def.vecPositions = vecPos;
        AsmRuntime rt(QStringLiteral("装配1"), def, strData);
        QStringList lstWarn;
        rt.open(&lstWarn);
        rt.vars().update([](AsmVarsData& d) {
            for (int p = 1; p <= 2; ++p) {
                d.mapTargets.insert(p, mark(100.0 * p, 50.0, 0.0));
                d.mapObjects.insert(p, mark(100.0 * p, 60.0, 0.0));
            }
        });
        AsmComputeIn in;
        QString strWhy;
        REQUIRE_MESSAGE(computeInputOf(rt, rt.vars().snapshot(), &in, &strWhy) == AsmErr::None, strWhy.toStdString());
        REQUIRE(in.vecObjects.size() == 2);
        REQUIRE(in.vecTargets.size() == 2);
        pvecH0->clear();
        for (int k = 0; k < 2; ++k) {
            CHECK(in.vecObjects[k].calib.bValid);
            CHECK(in.vecTargets[k].calib.bValid);
            CHECK(in.vecTargets[k].calib.h.arrH[0] == in.vecObjects[k].calib.h.arrH[0]);   // 20261011 ZJH 同一台相机
            pvecH0->push_back(in.vecObjects[k].calib.h.arrH[0]);
        }
    };
    QVector<double> vecH0;   // 20261011 ZJH 点 1、点 2 对象侧标定的 H[0]
    SUBCASE("原名") {
        calibsOf({position(QStringLiteral("目标1"), QStringLiteral("相机1"), AsmRole::Target, 1),
                  position(QStringLiteral("对象1"), QStringLiteral("相机1"), AsmRole::Object, 1),
                  position(QStringLiteral("目标2"), QStringLiteral("相机2"), AsmRole::Target, 2),
                  position(QStringLiteral("对象2"), QStringLiteral("相机2"), AsmRole::Object, 2)},
                 &vecH0);
    }
    SUBCASE("对象1 改名为 对象甲") {
        calibsOf({position(QStringLiteral("目标1"), QStringLiteral("相机1"), AsmRole::Target, 1),
                  position(QStringLiteral("对象甲"), QStringLiteral("相机1"), AsmRole::Object, 1),
                  position(QStringLiteral("目标2"), QStringLiteral("相机2"), AsmRole::Target, 2),
                  position(QStringLiteral("对象2"), QStringLiteral("相机2"), AsmRole::Object, 2)},
                 &vecH0);
    }
    SUBCASE("两个对象位置互换名字") {
        calibsOf({position(QStringLiteral("目标1"), QStringLiteral("相机1"), AsmRole::Target, 1),
                  position(QStringLiteral("对象2"), QStringLiteral("相机1"), AsmRole::Object, 1),
                  position(QStringLiteral("目标2"), QStringLiteral("相机2"), AsmRole::Target, 2),
                  position(QStringLiteral("对象1"), QStringLiteral("相机2"), AsmRole::Object, 2)},
                 &vecH0);
    }
    REQUIRE(vecH0.size() == 2);
    CHECK(vecH0[0] == info1.h.arrH[0]);   // 20261011 ZJH 点 1 是相机1
    CHECK(vecH0[1] == info2.h.arrH[0]);   // 20261011 ZJH 点 2 是相机2
}

TEST_CASE("Q2a-T4 标定: 运行时打开时把 v1 迁成 v2 并立即落盘（原文件留一份 .v1）；丢掉的位置进打开告警") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strData = dir.path() + QStringLiteral("/装配1");
    const QString strFile = strData + QStringLiteral("/calib.json");
    const quartz::align::CalibInfo info1 = sampleCalib(0.0);
    QJsonObject oPos;
    oPos.insert(QStringLiteral("对象1"), v1Entry(info1));
    oPos.insert(QStringLiteral("旧位置"), v1Entry(info1));   // 20261011 ZJH 定义里没有
    writeV1(strFile, oPos);
    AssemblyDef def;
    def.vecPositions = {position(QStringLiteral("目标1"), QStringLiteral("相机1"), AsmRole::Target, 1),
                        position(QStringLiteral("对象1"), QStringLiteral("相机1"), AsmRole::Object, 1)};
    AsmRuntime rt(QStringLiteral("装配1"), def, strData);
    QStringList lstWarn;
    REQUIRE(rt.open(&lstWarn));
    CHECK(lstWarn.join(QLatin1Char('\n')).contains(QStringLiteral("旧位置")));   // 20261011 ZJH 丢掉的点名
    quartz::align::CalibInfo got;
    REQUIRE(rt.calib().calibFor(QStringLiteral("相机1"), AsmRole::Object, &got));
    CHECK(got.h.arrH[0] == info1.h.arrH[0]);
    CHECK_FALSE(rt.calib().calibFor(QStringLiteral("相机1"), AsmRole::Target, &got));   // 20261011 ZJH 旧文件里没有目标位置的
    // 20261011 ZJH 已经落盘成 v2：不等下一次存
    const QJsonObject oFile = readJsonFile(strFile);
    CHECK(oFile.value(QStringLiteral("version")).toInt() == 2);
    CHECK(oFile.value(QStringLiteral("calibs")).toObject().keys() == QStringList{QStringLiteral("相机1/object")});
    // 20261011 ZJH 原文件留一份（降级或查问题用）
    const QJsonObject oV1 = readJsonFile(strFile + QStringLiteral(".v1"));
    CHECK(oV1.value(QStringLiteral("version")).toInt() == 1);
    CHECK(oV1.value(QStringLiteral("positions")).toObject().contains(QStringLiteral("旧位置")));
}

TEST_CASE("Q2a 评审 I3 改补偿量（设计 §3.2：在检查器里改、记审计）：组 / 基础 / 目标三种行逐轴写进引擎变量并立即落盘；行 / 轴越界、非有限数、目标补偿的角度拒绝且不动") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    AssemblyDef def;
    def.vecPositions = {position(QStringLiteral("目标1"), QStringLiteral("相机1"), AsmRole::Target, 1),
                        position(QStringLiteral("对象1"), QStringLiteral("相机1"), AsmRole::Object, 1)};
    const QString strData = dir.path() + QStringLiteral("/装配1");
    AsmRuntime rt(QStringLiteral("装配1"), def, strData);
    QStringList lstWarn;
    REQUIRE(rt.open(&lstWarn));
    QString strErr;
    const QString strProd = rt.vars().owner();   // 20261029 ZJH 审核 A3-2：界面上看到的品种（就是当前这个）；20261102 ZJH 第 2 刀：这份是谁的
    REQUIRE_MESSAGE(rt.setOffset(strProd, 3, 1, 0.25, &strErr), strErr.toStdString());                      // 20261011 ZJH 组 3 的 Y
    REQUIRE_MESSAGE(rt.setOffset(strProd, kAsmOffsetRowBase, 2, -0.5, &strErr), strErr.toStdString());     // 20261011 ZJH 基础补偿的 D
    REQUIRE_MESSAGE(rt.setOffset(strProd, kAsmOffsetRowTarget, 0, 0.125, &strErr), strErr.toStdString());  // 20261011 ZJH 目标补偿的 X
    const AsmVarsData v = rt.vars().snapshot();
    CHECK(v.offsetGroup(3).dY == 0.25);
    CHECK(v.baseOffset.dD == -0.5);
    CHECK(v.targetOffset.dX == 0.125);
    // 20261011 ZJH 已落盘：另起一份存取读同一个品种文件，值都在
    AsmVarsStore again(rt.vars().filePath(), rt.vars().owner());   // 20261102 ZJH 第 2 刀：同一个文件
    QString strWarn;
    REQUIRE(again.load(&strWarn));
    CHECK(again.snapshot().offsetGroup(3).dY == 0.25);
    CHECK(again.snapshot().baseOffset.dD == -0.5);
    // 20261011 ZJH 拒绝的几种：组号越界、轴越界、非有限数、目标补偿没有角度——都不改
    const quint64 nRev = rt.vars().revision();
    CHECK_FALSE(rt.setOffset(strProd, kAsmOffsetGroups, 0, 1.0, &strErr));
    CHECK_FALSE(rt.setOffset(strProd, 0, 3, 1.0, &strErr));
    CHECK_FALSE(rt.setOffset(strProd, 0, 0, std::numeric_limits<double>::quiet_NaN(), &strErr));
    CHECK_FALSE(rt.setOffset(strProd, kAsmOffsetRowTarget, 2, 1.0, &strErr));
    CHECK(rt.vars().revision() == nRev);
}

// 20261029 ZJH 审核 A3-2：改补偿量要认品种——检查器上看的是品种 P1，PLC 刚把引擎变量换成 P2（表还没刷）：拒、说明品种刚换了，
// P2 的补偿表不动、不落盘（原来 setOffset 不带品种，直接写进 P2 并落盘、审计记在 P2 名下）
// 20261102 ZJH 第 2 刀 P2（U1）：换成认配方——界面看的是换配方之前那份（owner 对不上）：拒、这份补偿表不动、不落盘
TEST_CASE("audit A3-2 offset edit: refused when the owner shown is not this recipe's vars; the table is not written") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    AssemblyDef def;
    def.vecPositions = {position(QStringLiteral("目标1"), QStringLiteral("相机1"), AsmRole::Target, 1),
                        position(QStringLiteral("对象1"), QStringLiteral("相机1"), AsmRole::Object, 1)};
    const QString strData = dir.path() + QStringLiteral("/装配1");   // 20261029 ZJH 数据目录
    const QString strVars = asmRecipeVarsFile(dir.path(), QStringLiteral("assets/P2"), QStringLiteral("装配1"));   // 20261102 ZJH 换成 P2 那份配方之后
    AsmRuntime rt(QStringLiteral("装配1"), def, strData, strVars, QStringLiteral("assets/P2"));
    QStringList lstWarn;
    REQUIRE(rt.open(&lstWarn));
    QString strErr;
    const quint64 nRev = rt.vars().revision();                         // 20261029 ZJH 改动计数（拒了就不该涨）
    CHECK_FALSE(rt.setOffset(QStringLiteral("assets/P1"), 0, 0, 0.25, &strErr));   // 20261102 ZJH 界面带的还是 P1 那份
    CHECK(strErr.contains(QStringLiteral("换过配方")));                 // 20261029 ZJH 说明原因（口径同 clearBias）
    CHECK(rt.vars().snapshot().offsetGroup(0).dX == 0.0);              // 20261029 ZJH 这份补偿表没被写
    CHECK(rt.vars().revision() == nRev);                               // 20261029 ZJH 一点没动
    CHECK_FALSE(QFile::exists(strVars));                               // 20261102 ZJH 没落盘
    // 20261029 ZJH 界面跟上了（带 P2）：照改、落盘
    REQUIRE_MESSAGE(rt.setOffset(QStringLiteral("assets/P2"), 0, 0, 0.25, &strErr), strErr.toStdString());
    CHECK(rt.vars().snapshot().offsetGroup(0).dX == 0.25);
    AsmVarsStore disk(strVars, QString());                             // 20261029 ZJH 再读盘：已落
    QString strWarn;
    REQUIRE(disk.load(&strWarn));
    CHECK(disk.snapshot().offsetGroup(0).dX == 0.25);
}

TEST_CASE("Q1-3 标定: 坏文件按空起并告警，原文件另存 .bad") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFile = dir.path() + QStringLiteral("/装配1/calib.json");
    QByteArray bytes;   // 20261011 ZJH Q2a-T4：几种坏法
    SUBCASE("不是 JSON") { bytes = QByteArray("[1,2"); }
    SUBCASE("v2 里一份缺走位像点") { bytes = QByteArray(R"({"version":2,"calibs":{"相机1/object":{"h":[1,0,0,0,1,0,0,0,1],"B":[0,0],"m":[0,0],"Q":[0,0,0],"phi":0,"valid":true}}})"); }
    SUBCASE("版本认不得") { bytes = QByteArray(R"({"version":3,"calibs":{}})"); }
    writeText(strFile, bytes);
    AsmCalibStore store(strFile);
    QString strWarn;
    CHECK(store.load(&strWarn));
    CHECK_FALSE(strWarn.isEmpty());
    CHECK(QFile::exists(strFile + QStringLiteral(".bad")));
    quartz::align::CalibInfo got;
    CHECK_FALSE(store.calibFor(QStringLiteral("相机1"), AsmRole::Object, &got));
    CHECK(store.keys().isEmpty());
    CHECK(store.legacyCount() == 0);
}

TEST_CASE("Q2a-T4 标定: 有非有限数（标定本身或附带残差）拒绝落盘并点名键，文件不动") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFile = dir.path() + QStringLiteral("/装配1/calib.json");
    AsmCalibStore store(strFile);
    QString strWarn, strErr;
    REQUIRE(store.load(&strWarn));
    store.setCalibFor(QStringLiteral("相机1"), AsmRole::Object, sampleCalib(0.0), sampleExtra());
    REQUIRE_MESSAGE(store.save(&strErr), strErr.toStdString());
    const QByteArray before = [&] {
        QFile f(strFile);
        REQUIRE(f.open(QIODevice::ReadOnly));
        return f.readAll();
    }();
    SUBCASE("标定里有 NaN") {
        quartz::align::CalibInfo bad = sampleCalib(0.0);
        bad.vRefineOffset.dX = std::numeric_limits<double>::quiet_NaN();
        store.setCalibFor(QStringLiteral("相机2"), AsmRole::Object, bad);
    }
    SUBCASE("附带残差里有 Inf") {
        AsmCalibExtra bad = sampleExtra();
        bad.vecResidual[3] = std::numeric_limits<double>::infinity();
        store.setCalibFor(QStringLiteral("相机2"), AsmRole::Object, sampleCalib(0.0), bad);
    }
    CHECK_FALSE(store.save(&strErr));
    CHECK(strErr.contains(QStringLiteral("相机2/object")));
    QFile f(strFile);
    REQUIRE(f.open(QIODevice::ReadOnly));
    CHECK(f.readAll() == before);   // 20261011 ZJH 文件不动
}

TEST_CASE("Q2a-T6 工位名做数据目录（Q1 M11）：Windows 非法字符换成全角，结尾的点与空格也换（Windows 会悄悄去掉，两个工位会撞进一个目录）") {
    CHECK(asmSafeDirName(QStringLiteral("装配1")) == QStringLiteral("装配1"));   // 20261011 ZJH 正常名字原样
    CHECK(asmSafeDirName(QStringLiteral("a<b>c:d\"e/f\\g|h?i*j")) == QStringLiteral("a＜b＞c：d＂e／f＼g｜h？i＊j"));   // i18n: skip（全角符号）
    CHECK(asmSafeDirName(QStringLiteral("装配. ")) == QStringLiteral("装配．　"));   // i18n: skip（全角点与全角空格）
    CHECK(asmSafeDirName(QStringLiteral("a.b c")) == QStringLiteral("a.b c"));       // 20261011 ZJH 中间的点与空格不动
    CHECK_FALSE(asmSafeDirName(QString()).isEmpty());                                // 20261011 ZJH 空名字也给一个能用的目录名
}

TEST_CASE("Q9b-T2 标定: 迁 v1 旧标定时跳过标定点——同名旧条目不迁进「相机/target」，照「不在拍照位置表里」告警") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFile = dir.path() + QStringLiteral("/装配1/calib.json");
    QJsonObject oPos;
    oPos.insert(QStringLiteral("位置1"), v1Entry(sampleCalib(0.0)));
    oPos.insert(QStringLiteral("标定1"), v1Entry(sampleCalib(2.0)));   // 20261012 ZJH 与标定点同名的旧条目（改过名的老位置）
    writeV1(strFile, oPos);
    AsmCalibStore store(strFile);
    QString strWarn;
    REQUIRE(store.load(&strWarn));
    AssemblyDef def;
    def.vecPositions = {position(QStringLiteral("位置1"), QStringLiteral("相机1"), AsmRole::Object, 1),
                        position(QStringLiteral("标定1"), QStringLiteral("相机3"), AsmRole::Calib, 0)};
    QStringList lstWarn;
    CHECK(store.migrateLegacy(def, &lstWarn) == 1);   // 20261012 ZJH 只迁了位置1
    CHECK(store.keys() == QStringList{QStringLiteral("相机1/object")});
    CHECK_FALSE(store.calibFor(QStringLiteral("相机3"), AsmRole::Target, nullptr));
    REQUIRE(lstWarn.size() == 1);
    CHECK(lstWarn.at(0).contains(QStringLiteral("标定1")));
}

// 20261029 ZJH 审核 A3-7：引擎变量里 Mark 的时刻原来直接 static_cast（手改成 1e30 是未定义行为）——照 msOf 判 0–2^53 的整数，越界按坏文件（告警、按空起、留 .bad）
TEST_CASE("audit A3-7 engine vars: a Mark time stamp out of range is a bad file (warned, started empty), not cast blindly") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strDir = dir.path() + QStringLiteral("/装配1");   // 20261029 ZJH 数据目录
    QString strWarn, strErr;
    {
        AsmVarsStore store(asmLegacyProductVarsFile(strDir, QStringLiteral("品种1")), QString());                                  // 20261029 ZJH 先落一份好的
        REQUIRE(store.load(&strWarn));
        store.update([](AsmVarsData& d) { d.mapTargets.insert(1, mark(1.0, 2.0, 0.0)); });
        REQUIRE_MESSAGE(store.save(&strErr), strErr.toStdString());
    }
    const QString strFile = strDir + QStringLiteral("/品种1.vars.json");
    const QJsonObject oGood = readJsonFile(strFile);                 // 20261029 ZJH 好的那份（每轮从它改）
    REQUIRE_FALSE(oGood.isEmpty());
    for (const double dBad : {1e30, -5.0, 2.5}) {                    // 20261029 ZJH 超出范围 / 负的 / 不是整数
        INFO(dBad);
        QJsonObject o = oGood;                                       // 20261029 ZJH 拷一份好的
        QJsonObject oTargets = o.value(QStringLiteral("targets")).toObject();
        QJsonObject oMark = oTargets.value(QStringLiteral("1")).toObject();
        oMark.insert(QStringLiteral("tsMs"), dBad);                   // 20261029 ZJH 手改坏
        oTargets.insert(QStringLiteral("1"), oMark);
        o.insert(QStringLiteral("targets"), oTargets);
        writeText(strFile, QJsonDocument(o).toJson());
        AsmVarsStore again(asmLegacyProductVarsFile(strDir, QStringLiteral("品种1")), QString());
        CHECK(again.load(&strWarn));         // 20261029 ZJH 读坏不算失败：按空起
        CHECK(strWarn.contains(QStringLiteral("tsMs")));             // 20261029 ZJH 点名字段
        CHECK(again.snapshot().mapTargets.isEmpty());                // 20261029 ZJH 没有拿一个瞎转的时刻用
    }
}

// 20261029 ZJH 审核 A3-7：标定文件里一份的时刻 ts 原来直接 static_cast——判 0–2^53 的整数，越界按坏文件（告警、另存 .bad、按空起）
TEST_CASE("audit A3-7 calibration: an entry time stamp out of range is a bad file (warned, kept as .bad), not cast blindly") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFile = dir.path() + QStringLiteral("/装配1/calib.json");
    QString strWarn, strErr;
    {
        AsmCalibStore store(strFile);                                // 20261029 ZJH 先落一份好的
        REQUIRE(store.load(&strWarn));
        store.setCalibFor(QStringLiteral("相机1"), AsmRole::Object, sampleCalib(0.0), sampleExtra());
        REQUIRE_MESSAGE(store.save(&strErr), strErr.toStdString());
    }
    QJsonObject o = readJsonFile(strFile);
    QJsonObject oCalibs = o.value(QStringLiteral("calibs")).toObject();
    QJsonObject oEntry = oCalibs.value(QStringLiteral("相机1/object")).toObject();
    REQUIRE(oEntry.contains(QStringLiteral("ts")));
    oEntry.insert(QStringLiteral("ts"), 1e30);                        // 20261029 ZJH 手改坏
    oCalibs.insert(QStringLiteral("相机1/object"), oEntry);
    o.insert(QStringLiteral("calibs"), oCalibs);
    writeText(strFile, QJsonDocument(o).toJson());
    AsmCalibStore again(strFile);
    CHECK(again.load(&strWarn));                                      // 20261029 ZJH 读坏不算失败：按空起
    CHECK_FALSE(strWarn.isEmpty());                                   // 20261029 ZJH 告警
    CHECK(QFile::exists(strFile + QStringLiteral(".bad")));           // 20261029 ZJH 坏文件留证据
    CHECK_FALSE(again.calibFor(QStringLiteral("相机1"), AsmRole::Object, nullptr));   // 20261029 ZJH 没有拿瞎转的时刻用
}

// 20261102 ZJH 第 2 刀 P3（U1 / D2）：另存为新配方「照抄当前」——基准、补偿表 / 基础 / 目标补偿、拾取示教槽、不认识的键照抄；
// EWMA 与每一拍的状态（目标 / 对象 / 料 Mark、最近输出、残差、当前轴位、记下的抓取位、最近一次拾取）清掉
TEST_CASE("k2-P3 (D2) forked vars for a copied recipe keep references, offsets and pick teach slots and drop EWMA and per-shot state") {
    AsmVarsData src;
    src.mapRefs.insert(QStringLiteral("装配1·上料1"), AsmRefPose{320.5, 240.25, 1.5, QStringLiteral("相机1"), QString()});
    src.vecOffsetGroups[3] = quartz::align::OffsetEntry{0.01, -0.02, 0.3};
    src.baseOffset = quartz::align::OffsetEntry{0.001, 0.002, 0.003};
    src.targetOffset = quartz::align::OffsetEntry{0.04, -0.06, 0.0};
    src.pick.vecSlots[1].bValid = true;
    src.pick.bHasGrip = true;
    src.pick.bHasLast = true;
    src.mapTargets.insert(1, mark(1.0, 2.0, 0.0));
    src.mapObjects.insert(1, mark(3.0, 4.0, 0.0));
    src.mapParts.insert(1, mark(5.0, 6.0, 0.0));
    src.bHasOutput = true;
    src.bHasResidual = true;
    src.axisCurrent = quartz::align::Axis3{1.0, 2.0, 3.0};
    src.ewma.nUpdates = 7;
    src.ewma.poseBias = quartz::align::Pose{0.01, 0.0, 0.0};
    src.extra.insert(QStringLiteral("future"), 42);
    const AsmVarsData d = asmForkedVars(src);
    REQUIRE(d.mapRefs.contains(QStringLiteral("装配1·上料1")));
    CHECK(d.mapRefs.value(QStringLiteral("装配1·上料1")).dY == 240.25);
    CHECK(d.mapRefs.value(QStringLiteral("装配1·上料1")).strCamera == QStringLiteral("相机1"));
    CHECK(d.vecOffsetGroups[3].dY == -0.02);
    CHECK(d.baseOffset.dD == 0.003);
    CHECK(d.targetOffset.dX == 0.04);
    CHECK(d.pick.vecSlots[1].bValid);
    CHECK_FALSE(d.pick.bHasGrip);
    CHECK_FALSE(d.pick.bHasLast);
    CHECK(d.mapTargets.isEmpty());
    CHECK(d.mapObjects.isEmpty());
    CHECK(d.mapParts.isEmpty());
    CHECK_FALSE(d.bHasOutput);
    CHECK_FALSE(d.bHasResidual);
    CHECK(d.axisCurrent.dX == 0.0);
    CHECK(d.ewma.nUpdates == 0);
    CHECK(d.ewma.poseBias.dX == 0.0);
    CHECK(d.extra.value(QStringLiteral("future")).toInt() == 42);
}
