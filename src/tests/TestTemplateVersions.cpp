// 20261011 ZJH Q2c-T4：模板版本库的用例（设计 §5）。清单往返、号递增、坏清单不当空表、线上版本按值识别、文件指纹核对、清单路径。
#include <doctest/doctest.h>
#include "TemplateVersions.h"

#include <QDir>
#include <QFile>
#include <QUuid>
#include <atomic>   // 20261015 ZJH Q12c-T2 并发读写的计数
#include <mutex>    // 20261015 ZJH Q12c-T2 第一条读失败的原因
#include <thread>   // 20261015 ZJH Q12c-T2 读线程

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

// 20261029 ZJH 全仓审核 A1-6：清单文件名经净化后会撞名（空白与 \/:*?"<>| 都换成下划线，Windows 又不分大小写）——
// 同一工位的「形状匹配 2」与「形状匹配_2」落到同一份清单。修前读写都不核清单里记的条目键：两个节点的版本号交错，
// 撤回时可能把另一节点那一版的建模参数写进本节点。现在按条目键核：不是自己的清单拒绝追加 / 记回测并说原因
TEST_CASE("A1-6 审核 两个模板条目的清单文件名净化后撞名：后来的条目追加 / 记回测时认出清单不是自己的，拒绝并说原因；原清单不动、同一条目照常") {
    VersionsDir d;                                                                       // 20261029 ZJH 临时 recipes 目录
    TemplateVersionStore store(d.strDir, QStringLiteral("assets/P1"));                   // 20261029 ZJH 版本库
    const QString strStation = QStringLiteral("工位1");                                  // 20261029 ZJH 同一工位
    const QString strFileA = versionStoreSegment(QStringLiteral("形状匹配 2"));          // 20261029 ZJH 节点「形状匹配 2」的文件键
    const QString strFileB = versionStoreSegment(QStringLiteral("形状匹配_2"));          // 20261029 ZJH 节点「形状匹配_2」的文件键
    REQUIRE(strFileA == strFileB);                                                       // 20261029 ZJH 前提：净化后撞名
    const QString strEntryA = QStringLiteral("工位1/形状匹配 2");                        // 20261029 ZJH 条目 A 的逻辑键
    const QString strEntryB = QStringLiteral("工位1/形状匹配_2");                        // 20261029 ZJH 条目 B 的逻辑键
    QString strErr;                                                                      // 20261029 ZJH 原因
    TemplateVersion vA = mkVersion(QStringLiteral("assets/P1/工位1/a.v1.ref.png"), verRoi(1, 2, 3, 4));   // 20261029 ZJH A 的第一版
    REQUIRE_MESSAGE(store.append(strStation, strFileA, strEntryA, &vA, &strErr), strErr.toStdString());   // 20261029 ZJH A 先建清单
    // 20261029 ZJH B 往同一份清单追加：清单记的是 A，拒绝（修前成功、版本号接着 A 的往下排）
    TemplateVersion vB = mkVersion(QStringLiteral("assets/P1/工位1/b.v1.ref.png"), verRoi(5, 6, 7, 8));
    strErr.clear();
    CHECK_FALSE(store.append(strStation, strFileB, strEntryB, &vB, &strErr));
    CHECK(strErr.contains(strEntryA));                                                   // 20261029 ZJH 原因点名清单真正属于的条目
    // 20261029 ZJH B 记最近一次回测：同样拒绝（不让 B 的回测盖到 A 的清单上）
    strErr.clear();
    CHECK_FALSE(store.setLastBacktest(strStation, strFileB, strEntryB, QJsonObject{{QStringLiteral("pass"), false}}, &strErr));
    CHECK(strErr.contains(strEntryA));
    // 20261029 ZJH 原清单不动：只有 A 的一版、条目键仍是 A、没有最近回测
    QVector<TemplateVersion> vec;
    QJsonObject last;
    REQUIRE(store.load(strStation, strFileA, &vec, &last, &strErr));
    REQUIRE(vec.size() == 1);
    CHECK(vec[0].params.value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/P1/工位1/a.v1.ref.png"));
    CHECK(last.isEmpty());
    // 20261029 ZJH 带条目键的读：B 读不到 A 的版本（不列出、不给撤回），A 照常读
    strErr.clear();
    CHECK_FALSE(store.load(strStation, strFileB, &vec, &last, &strErr, strEntryB));
    CHECK(strErr.contains(strEntryA));
    CHECK(vec.isEmpty());                                                                // 20261029 ZJH 不把别人的版本交出来
    REQUIRE_MESSAGE(store.load(strStation, strFileA, &vec, &last, &strErr, strEntryA), strErr.toStdString());
    CHECK(vec.size() == 1);
#ifdef Q_OS_WIN
    // 20261029 ZJH 只差大小写的条目键（Windows 上是同一个文件名：节点只改了大小写）仍认作同一条目，历史不丢
    TemplateVersion vS = mkVersion(QStringLiteral("assets/P1/工位1/s.v1.ref.png"), verRoi(2, 2, 2, 2));   // 20261029 ZJH 节点 Shape 的第一版
    REQUIRE_MESSAGE(store.append(strStation, QStringLiteral("Shape"), QStringLiteral("工位1/Shape"), &vS, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(store.load(strStation, QStringLiteral("shape"), &vec, &last, &strErr, QStringLiteral("工位1/shape")), strErr.toStdString());
    CHECK(vec.size() == 1);
#endif
    // 20261029 ZJH 同一条目照常追加（号 = 2）
    TemplateVersion vA2 = mkVersion(QStringLiteral("assets/P1/工位1/a.v2.ref.png"), verRoi(9, 9, 9, 9));
    REQUIRE_MESSAGE(store.append(strStation, strFileA, strEntryA, &vA2, &strErr), strErr.toStdString());
    CHECK(vA2.nVersion == 2);
    // 20261029 ZJH 兼容：没写条目键的清单（手写 / 更早的格式）照常追加，不因核对而「丢失」
    writeFile(store.manifestPath(strStation, QStringLiteral("老清单")), QByteArray(R"({"versions":[{"v":1,"params":{"x":1}}]})"));
    TemplateVersion vOld = mkVersion(QStringLiteral("assets/P1/工位1/old.v2.ref.png"), verRoi(1, 1, 1, 1));
    REQUIRE_MESSAGE(store.append(strStation, QStringLiteral("老清单"), QStringLiteral("工位1/老清单"), &vOld, &strErr), strErr.toStdString());
    CHECK(vOld.nVersion == 2);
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

// 20261015 ZJH Q12c-T2（设计 docs/superpowers/specs/2026-10-15-quartz-q12c-ui-thread-io-design.md §3，裁定 Q12c-R3）：模板状态挪到后台线程读清单之后，
// 界面线程同时追加 / 记回测会撞上——Windows 上读的一方开着文件（Qt 打开不带 FILE_SHARE_DELETE），QSaveFile 提交（MoveFileEx 替换）就失败，
// 丢一版历史或整次训练作废。版本库按清单路径加锁：一条线程反复读，另一条连追加 200 版、每 10 版记一次回测，读写一次都不失败、最后 200 版齐全
TEST_CASE("Q12c-T2 template version store: appends and backtest records never fail while another thread keeps loading the same manifest") {
    VersionsDir d;
    const TemplateVersionStore store(d.strDir, QStringLiteral("assets/P1"));   // 20261015 ZJH 读的一方用这一个（const：load 只读）
    TemplateVersionStore storeWriter(d.strDir, QStringLiteral("assets/P1"));   // 20261015 ZJH 写的一方另一个对象（同一份清单，像界面与后台各建各的）
    const QString strStation = QStringLiteral("工位1");       // 20261015 ZJH 工位
    const QString strKey = QStringLiteral("形状匹配");        // 20261015 ZJH 文件键
    const QString strEntry = QStringLiteral("工位1/形状匹配");   // 20261015 ZJH 条目键
    std::atomic<bool> bStop{false};      // 20261015 ZJH 读线程停
    std::atomic<int> nLoads{0};          // 20261015 ZJH 读了几次
    std::atomic<int> nLoadFails{0};      // 20261015 ZJH 读失败几次（应为 0）
    std::mutex mtxErr;                   // 20261015 ZJH 保护第一条读失败的原因
    QString strFirstLoadErr;             // 20261015 ZJH 第一条读失败的原因
    std::thread thReader([&] {
        while (!bStop.load()) {   // 20261015 ZJH 一直读到写完
            QVector<TemplateVersion> vec;   // 20261015 ZJH 版本表
            QJsonObject last;               // 20261015 ZJH 最近回测
            QString strErr;                 // 20261015 ZJH 原因
            if (!store.load(strStation, strKey, &vec, &last, &strErr)) {   // 20261015 ZJH 读失败：记一笔
                nLoadFails.fetch_add(1);
                std::lock_guard<std::mutex> lk(mtxErr);
                if (strFirstLoadErr.isEmpty()) strFirstLoadErr = strErr;
            }
            nLoads.fetch_add(1);
        }
    });
    int nWriteFails = 0;          // 20261015 ZJH 追加 / 记回测失败几次（应为 0）
    QString strFirstWriteErr;     // 20261015 ZJH 第一条写失败的原因
    for (int i = 0; i < 200; ++i) {   // 20261015 ZJH 连追加 200 版
        TemplateVersion v = mkVersion(QStringLiteral("r%1.png").arg(i), verRoi(i, 0, i + 1, 1));   // 20261015 ZJH 一版
        QString strErr;   // 20261015 ZJH 原因
        if (!storeWriter.append(strStation, strKey, strEntry, &v, &strErr)) {   // 20261015 ZJH 追加失败：记一笔
            ++nWriteFails;
            if (strFirstWriteErr.isEmpty()) strFirstWriteErr = strErr;
        }
        if (i % 10 == 0 && !storeWriter.setLastBacktest(strStation, strKey, strEntry, QJsonObject{{QStringLiteral("pass"), true}}, &strErr)) {   // 20261015 ZJH 记回测
            ++nWriteFails;
            if (strFirstWriteErr.isEmpty()) strFirstWriteErr = strErr;
        }
    }
    bStop.store(true);   // 20261015 ZJH 停读线程
    thReader.join();
    INFO("loads " << nLoads.load() << ", load fails " << nLoadFails.load() << " first: " << strFirstLoadErr.toStdString()
                  << " | write fails " << nWriteFails << " first: " << strFirstWriteErr.toStdString());
    CHECK(nLoads.load() > 0);        // 20261015 ZJH 真的在并发读
    CHECK(nWriteFails == 0);         // 20261015 ZJH 写一次都没失败
    CHECK(nLoadFails.load() == 0);   // 20261015 ZJH 读也一次都没失败
    QVector<TemplateVersion> vec;    // 20261015 ZJH 最后读回
    QJsonObject last;
    QString strErr;
    REQUIRE(store.load(strStation, strKey, &vec, &last, &strErr));
    CHECK(vec.size() == 200);        // 20261015 ZJH 一版都没丢
}
