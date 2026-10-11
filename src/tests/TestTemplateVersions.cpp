// 20261011 ZJH Q2c-T4：模板版本库的用例（设计 §5）。清单往返、号递增、坏清单不当空表、线上版本按值识别、文件指纹核对、清单路径。
#include <doctest/doctest.h>
#include "TemplateVersions.h"

#include <QDir>
#include <QFile>
#include <QUuid>

using namespace quartz::vision;

namespace {
// 20261011 ZJH 临时 recipes 目录（用例结束删）
struct VersionsDir {
    QString strDir = QDir::tempPath() + QStringLiteral("/quartz_tplver_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    VersionsDir() { QDir().mkpath(strDir); }
    ~VersionsDir() { QDir(strDir).removeRecursively(); }
};
// 20261011 ZJH 写一个小文件
void writeFile(const QString& strPath, const QByteArray& ba) {
    QDir().mkpath(QFileInfo(strPath).absolutePath());
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(ba);
}
QVariantMap verRoi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
TemplateVersion mkVersion(const QString& strRef, const QVariantMap& roi) {
    TemplateVersion v;
    v.nTimeMs = 1760140000000;
    v.strUser = QStringLiteral("工程师甲");
    v.strNote = QStringLiteral("调机重训 · 训练图 = 当前帧");
    v.strKind = QStringLiteral("train");
    v.params = QVariantMap{{QStringLiteral("refImage"), strRef}, {QStringLiteral("modelRoi"), roi}, {QStringLiteral("contrast"), 30}};
    v.backtest = QJsonObject{{QStringLiteral("pass"), true}, {QStringLiteral("n"), 20}};
    return v;
}
}   // namespace

TEST_CASE("Q2c-T4 版本库：追加与读回往返，号递增") {
    VersionsDir d;
    TemplateVersionStore store(d.strDir, QStringLiteral("assets/P1"));
    TemplateVersion v1 = mkVersion(QStringLiteral("assets/P1/工位1/形状匹配.v1-a.ref.png"), verRoi(1, 2, 3, 4));
    v1.files = {TemplateFileRef{QStringLiteral("assets/P1/工位1/形状匹配.v1-a.ref.png"), QStringLiteral("abc")}};
    QString strErr;
    REQUIRE_MESSAGE(store.append(QStringLiteral("工位1"), QStringLiteral("形状匹配"), QStringLiteral("工位1/形状匹配"), &v1, &strErr), strErr.toStdString());
    CHECK(v1.nVersion == 1);
    TemplateVersion v2 = mkVersion(QStringLiteral("assets/P1/工位1/形状匹配.v2-b.ref.png"), verRoi(5, 6, 7, 8));
    REQUIRE(store.append(QStringLiteral("工位1"), QStringLiteral("形状匹配"), QStringLiteral("工位1/形状匹配"), &v2, &strErr));
    CHECK(v2.nVersion == 2);
    QVector<TemplateVersion> vec;
    QJsonObject last;
    REQUIRE(store.load(QStringLiteral("工位1"), QStringLiteral("形状匹配"), &vec, &last, &strErr));
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].nVersion == 1);
    CHECK(vec[0].strUser == QStringLiteral("工程师甲"));
    CHECK(vec[0].strNote == QStringLiteral("调机重训 · 训练图 = 当前帧"));
    CHECK(vec[0].strKind == QStringLiteral("train"));
    CHECK(vec[0].nTimeMs == 1760140000000);
    REQUIRE(vec[0].files.size() == 1);
    CHECK(vec[0].files[0].strMd5 == QStringLiteral("abc"));
    CHECK(vec[0].backtest.value(QStringLiteral("n")).toInt() == 20);
    CHECK(sameModelParams(vec[1].params, v2.params));
    CHECK(last.isEmpty());
    // 20261011 ZJH 最近一次回测（没通过也记）
    REQUIRE(store.setLastBacktest(QStringLiteral("工位1"), QStringLiteral("形状匹配"), QStringLiteral("工位1/形状匹配"),
                                  QJsonObject{{QStringLiteral("pass"), false}, {QStringLiteral("reason"), QStringLiteral("模型框太小")}}, &strErr));
    REQUIRE(store.load(QStringLiteral("工位1"), QStringLiteral("形状匹配"), &vec, &last, &strErr));
    CHECK(vec.size() == 2);   // 20261011 ZJH 记回测不动版本
    CHECK(last.value(QStringLiteral("reason")).toString() == QStringLiteral("模型框太小"));
    // 20261011 ZJH 再追加一版：号 = 已有最大号 + 1（记回测那一下没占号）
    TemplateVersion v3 = mkVersion(QStringLiteral("x.png"), verRoi(0, 0, 9, 9));
    REQUIRE(store.append(QStringLiteral("工位1"), QStringLiteral("形状匹配"), QStringLiteral("工位1/形状匹配"), &v3, &strErr));
    CHECK(v3.nVersion == 3);
}

TEST_CASE("Q2c-T4 版本库：清单不在 = 空表；坏了报错不当空表、拒绝追加") {
    VersionsDir d;
    TemplateVersionStore store(d.strDir, QStringLiteral("assets"));
    QVector<TemplateVersion> vec{TemplateVersion()};
    QJsonObject last{{QStringLiteral("x"), 1}};
    QString strErr;
    REQUIRE(store.load(QStringLiteral("工位1"), QStringLiteral("没有"), &vec, &last, &strErr));
    CHECK(vec.isEmpty());
    CHECK(last.isEmpty());
    // 20261011 ZJH 写一份坏清单
    writeFile(store.manifestPath(QStringLiteral("工位1"), QStringLiteral("坏")), QByteArray("{ 坏了"));
    CHECK_FALSE(store.load(QStringLiteral("工位1"), QStringLiteral("坏"), &vec, &last, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    TemplateVersion v = mkVersion(QStringLiteral("a.png"), verRoi(1, 1, 2, 2));
    CHECK_FALSE(store.append(QStringLiteral("工位1"), QStringLiteral("坏"), QStringLiteral("工位1/坏"), &v, &strErr));   // 20261011 ZJH 不能拿空表覆盖历史
    QFile f(store.manifestPath(QStringLiteral("工位1"), QStringLiteral("坏")));
    REQUIRE(f.open(QIODevice::ReadOnly));
    CHECK(f.readAll() == QByteArray("{ 坏了"));   // 20261011 ZJH 坏文件原样留着，给人查
}

TEST_CASE("Q2c-T4 版本库：线上 = 与当前相同的最新一版；数按值比、对象键序无关、键集不同不算") {
    QVector<TemplateVersion> vec;
    TemplateVersion a = mkVersion(QStringLiteral("a.png"), verRoi(805, 2, 900, 4));
    a.nVersion = 1;
    TemplateVersion b = mkVersion(QStringLiteral("b.png"), verRoi(5, 6, 7, 8));
    b.nVersion = 2;
    TemplateVersion c = a;   // 20261011 ZJH 第 3 版回到与第 1 版相同的参数（撤回过再训一样的）
    c.nVersion = 3;
    vec << a << b << c;
    // 20261011 ZJH 当前值：805.0（double）与快照里的 805 是同一个数；ROI 键序不同
    QVariantMap cur{{QStringLiteral("contrast"), 30.0}, {QStringLiteral("refImage"), QStringLiteral("a.png")},
                    {QStringLiteral("modelRoi"), QVariantMap{{"c2", 4}, {"r2", 900.0}, {"c1", 2}, {"r1", 805.0}}}};
    CHECK(onlineVersion(vec, cur) == 3);   // 20261011 ZJH 最新的那一版
    cur.insert(QStringLiteral("refImage"), QStringLiteral("别的.png"));
    CHECK(onlineVersion(vec, cur) == 0);
    CHECK(sameModelParams(QVariantMap{{"a", 805}}, QVariantMap{{"a", 805.0}}));
    CHECK_FALSE(sameModelParams(QVariantMap{{"a", 1}}, QVariantMap{{"a", 1}, {"b", 2}}));
    CHECK_FALSE(sameModelParams(QVariantMap{{"a", QStringLiteral("x")}}, QVariantMap{{"a", QStringLiteral("y")}}));
    CHECK(sameModelParams(QVariantMap{{"o", QVariantMap{{"row", 1.0}, {"col", 2}}}}, QVariantMap{{"o", QVariantMap{{"col", 2.0}, {"row", 1}}}}));
    CHECK_FALSE(sameModelParams(QVariantMap{{"o", QVariantMap{{"row", 1.0}}}}, QVariantMap{{"o", QVariantMap{{"row", 1.5}}}}));
}

TEST_CASE("Q2c-T4 版本库：文件指纹——在且对才放行，改过 / 删了点名；路径中文可用") {
    VersionsDir d;
    const QString strRel = QStringLiteral("assets/工位1/形状匹配.v1-a.ref.png");
    writeFile(d.strDir + QLatin1Char('/') + strRel, QByteArray("参考图内容"));
    const QVector<TemplateFileRef> refs = templateFileRefs({strRel, QString(), strRel}, d.strDir);
    REQUIRE(refs.size() == 1);   // 20261011 ZJH 空路径跳过、同一路径只记一次
    CHECK(refs[0].strMd5 == fileMd5(d.strDir + QLatin1Char('/') + strRel));
    CHECK_FALSE(refs[0].strMd5.isEmpty());
    TemplateVersion v;
    v.files = refs;
    QString strWhy;
    CHECK(verifyVersionFiles(v, d.strDir, &strWhy));
    writeFile(d.strDir + QLatin1Char('/') + strRel, QByteArray("被改过"));   // 20261011 ZJH 旧窗口原地覆盖了它
    CHECK_FALSE(verifyVersionFiles(v, d.strDir, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("形状匹配.v1-a.ref.png")));
    REQUIRE(QFile::remove(d.strDir + QLatin1Char('/') + strRel));
    CHECK_FALSE(verifyVersionFiles(v, d.strDir, &strWhy));
    CHECK(fileMd5(d.strDir + QStringLiteral("/没有.png")).isEmpty());
    // 20261011 ZJH 清单路径：<recipes>/<前缀>/<工位>/versions/<文件键>.json；工位名里的非法字符换掉
    TemplateVersionStore store(d.strDir, QStringLiteral("assets/P1"));
    CHECK(store.manifestPath(QStringLiteral("装配1·左目标"), QStringLiteral("Mark@p1c0"))
          == d.strDir + QStringLiteral("/assets/P1/装配1·左目标/versions/Mark@p1c0.json"));
    CHECK(store.manifestPath(QStringLiteral("a/b"), QStringLiteral("k")).endsWith(QStringLiteral("/a_b/versions/k.json")));
}
