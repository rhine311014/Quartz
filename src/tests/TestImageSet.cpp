// 20260915 ZJH M3-T3：图集扫描——扩展名过滤、一层子目录、按名排序、原判定三来源（index.json > 子目录 OK/NG > 前缀 OK_/NG_）、坏索引报错
#include <doctest/doctest.h>
#include "ImageSet.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
using namespace quartz::ui;

namespace {
void touch(const QString& strPath, const QByteArray& data = "x") { QFile f(strPath); REQUIRE(f.open(QIODevice::WriteOnly)); f.write(data); }
}

TEST_CASE("ImageSet: 扫描与原判定") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QDir d(tmp.path());
    touch(d.filePath("OK_a.png"));
    touch(d.filePath("ng-b.jpg"));
    touch(d.filePath("e.bmp"));
    touch(d.filePath("notes.txt"));
    REQUIRE(d.mkdir("OK")); REQUIRE(d.mkdir("NG")); REQUIRE(d.mkdir("deep"));
    touch(d.filePath("OK/c.tif"));
    touch(d.filePath("NG/d.PNG"));
    REQUIRE(QDir(d.filePath("deep")).mkdir("deeper"));
    touch(d.filePath("deep/deeper/f.png"));   // 两层深：不扫
    ImageSet set;
    QString strErr;
    REQUIRE(scanImageSet(tmp.path(), &set, &strErr));
    REQUIRE(set.vecEntries.size() == 5);
    CHECK(set.vecEntries[0].strName == "NG/d.PNG");   // 按相对名排序（大写 N 在小写前）
    CHECK(set.vecEntries[0].nHint == 0);
    CHECK(set.vecEntries[1].strName == "OK/c.tif");
    CHECK(set.vecEntries[1].nHint == 1);
    CHECK(set.vecEntries[2].strName == "OK_a.png");
    CHECK(set.vecEntries[2].nHint == 1);
    CHECK(set.vecEntries[3].strName == "e.bmp");
    CHECK(set.vecEntries[3].nHint == -1);
    CHECK(set.vecEntries[4].strName == "ng-b.jpg");
    CHECK(set.vecEntries[4].nHint == 0);
    CHECK_FALSE(scanImageSet(tmp.path() + "/nope", &set, &strErr));
    CHECK(strErr.contains("不存在"));
    CHECK(verdictHintOf("x/y/OK/z.png") == 1);
    CHECK(verdictHintOf("plain.png") == -1);
}

TEST_CASE("ImageSet: index.json 覆盖原判定与件号；坏索引报错但图照样在") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QDir d(tmp.path());
    touch(d.filePath("e.bmp"));
    touch(d.filePath("OK_a.png"));
    touch(d.filePath("index.json"), R"({"items":[{"file":"e.bmp","ok":false,"partNo":9},{"file":"OK_a.png","ok":false}]})");
    ImageSet set;
    QString strErr;
    REQUIRE(scanImageSet(tmp.path(), &set, &strErr));
    REQUIRE(applyIndexJson(&set, &strErr));
    REQUIRE(set.vecEntries.size() == 2);
    CHECK(set.vecEntries[0].strName == "OK_a.png");
    CHECK(set.vecEntries[0].nHint == 0);   // 索引说 NG，压过文件名前缀
    CHECK(set.vecEntries[1].nHint == 0);
    CHECK(set.vecEntries[1].nPartNo == 9);
    touch(d.filePath("index.json"), "not json");
    ImageSet set2;
    REQUIRE(scanImageSet(tmp.path(), &set2, &strErr));
    CHECK_FALSE(applyIndexJson(&set2, &strErr));
    CHECK(set2.vecEntries.size() == 2);
    ImageSet set3; set3.strDir = tmp.path() + "/nowhere";
    CHECK(applyIndexJson(&set3, &strErr));   // 没有索引不算错
}

// 20261111 ZJH 评审 G1：同组帧（_C<n>）不进图集——否则「原判定 / 误判」统计被第二路的图翻倍；汇总里数出跳过了几张
TEST_CASE("ImageSet: peer frames (_C<n>) are skipped and counted") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QDir d(tmp.path());
    touch(d.filePath("NG_142305_017_P42_S12.bmp"));
    touch(d.filePath("NG_142305_017_P42_S12_C2.bmp"));
    touch(d.filePath("NG_142305_017_P42_S12_C3.png"));
    REQUIRE(d.mkdir("OK"));
    touch(d.filePath("OK/OK_142306_000_S13.jpg"));
    touch(d.filePath("OK/OK_142306_000_S13_C2.jpg"));
    ImageSet set;
    QString strErr;
    REQUIRE(scanImageSet(tmp.path(), &set, &strErr));
    REQUIRE(set.vecEntries.size() == 2);   // 20261111 ZJH 只剩两张主路图
    CHECK(set.vecEntries[0].strName == "NG_142305_017_P42_S12.bmp");
    CHECK(set.vecEntries[1].strName == "OK/OK_142306_000_S13.jpg");
    CHECK(set.nSkippedPeers == 3);         // 20261111 ZJH 跳过 3 张同组帧
}
