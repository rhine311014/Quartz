// 20260926 ZJH B7 后半：把勾选的参数推到其它配方文件——规划（改哪些、钳位、跳过没设定的节点、值一样不算改）
// 与落盘（先备份再原子存）。规划是纯函数；落盘用临时目录
#include <doctest/doctest.h>
#include "RecipePush.h"
#include "PluginHost.h"
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>   // 20260926 ZJH R14：「无改动」比修改时间
#include <QTemporaryDir>

using namespace quartz;
using namespace quartz::ui;
using namespace quartz::vision;

namespace {
ToolRegistry& reg() { static ToolRegistry s; static bool b = false; if (!b) { PluginHost h; h.loadAll(QCoreApplication::applicationDirPath() + "/plugins/tools", s); b = true; } return s; }

RecipeDoc makeDoc() {
    RecipeDoc doc;
    doc.strName = QStringLiteral("φ12");
    doc.strFlow = QStringLiteral("AA区圆角");
    abi::ParamSet blob;
    blob.set(QStringLiteral("grayMin"), 100.0);
    blob.set(QStringLiteral("countMax"), 3.0);
    doc.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("斑点")), blob);
    return doc;
}
PushItem item(const QString& strNode, const QString& strKey, const QVariant& v) {
    PushItem it;
    it.strStation = QStringLiteral("工位1");
    it.strNode = strNode;
    it.strType = QStringLiteral("Blob");
    it.strKey = strKey;
    it.strLabel = strKey;
    it.varValue = v;
    return it;
}
}

TEST_CASE("B7 推参数: 改的写、一样的不算、越界钳位并说明、没设定的节点整节点跳过") {
    RecipeDoc doc = makeDoc();
    const QVector<PushItem> vecItems{
        item(QStringLiteral("斑点"), QStringLiteral("countMax"), 5.0),      // 3 → 5：改
        item(QStringLiteral("斑点"), QStringLiteral("grayMin"), 100),       // 100 → 100（int 对 double）：不算改
        item(QStringLiteral("斑点"), QStringLiteral("grayMax"), 999.0),     // 规格上限 255：钳位
        item(QStringLiteral("斑点"), QStringLiteral("countMin"), -1e9),     // 文件里没写、缺省就是 -1e9：不算改
        item(QStringLiteral("没有的节点"), QStringLiteral("countMax"), 1.0),   // 配方没设定过：跳过
        item(QStringLiteral("没有的节点"), QStringLiteral("countMin"), 1.0),   // 同一节点只说一次
    };
    const PushPlan plan = planPush(doc, QStringLiteral("φ12"), QStringLiteral("x.recipe.json"), vecItems, reg());
    REQUIRE(plan.vecChanges.size() == 2);
    CHECK(plan.vecChanges[0].strKey == QStringLiteral("countMax"));
    CHECK(plan.vecChanges[0].varOld.toDouble() == doctest::Approx(3.0));
    CHECK(plan.vecChanges[0].varNew.toDouble() == doctest::Approx(5.0));
    CHECK(plan.vecChanges[0].strNote.isEmpty());
    CHECK(plan.vecChanges[1].strKey == QStringLiteral("grayMax"));
    CHECK(plan.vecChanges[1].varNew.toDouble() == doctest::Approx(255.0));   // 钳到规格上限
    CHECK(plan.vecChanges[1].strNote.contains(QStringLiteral("按规格写成 255")));
    CHECK_FALSE(plan.vecChanges[1].varOld.isValid());                          // 文件里原先没写
    REQUIRE(plan.lstSkipped.size() == 1);
    CHECK(plan.lstSkipped[0].contains(QStringLiteral("没有的节点")));
    // doc 内存里已经改了，而且只写了那两个键（grayMin 没被补写成全量）
    const abi::ParamSet& ps = doc.mapParams.value(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("斑点")));
    CHECK(ps.value(QStringLiteral("countMax")).toDouble() == doctest::Approx(5.0));
    CHECK(ps.value(QStringLiteral("grayMax")).toDouble() == doctest::Approx(255.0));
    CHECK_FALSE(ps.contains(QStringLiteral("areaMin")));   // 没推的键不因校验被补进文件
    // 预览文字
    const QString strText = pushPlanText({plan});
    CHECK(strText.contains(QStringLiteral("写 2 项")));
    CHECK(strText.contains(QStringLiteral("跳过 1 项")));
    CHECK(strText.contains(QStringLiteral("3 → 5")));
}

TEST_CASE("B7 推参数: 落盘先备份再存，改动记进文件；没有改动什么都不做") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strPath = dir.path() + QStringLiteral("/φ12.recipe.json");
    RecipeDoc doc = makeDoc();
    QString strErr;
    REQUIRE_MESSAGE(doc.save(strPath, &strErr), strErr.toStdString());

    const PushPlan plan = planPush(doc, QStringLiteral("φ12"), strPath, {item(QStringLiteral("斑点"), QStringLiteral("countMax"), 7.0)}, reg());
    REQUIRE(plan.vecChanges.size() == 1);
    REQUIRE_MESSAGE(writePush(plan, doc, &strErr), strErr.toStdString());
    // 备份在、内容是改前的；正文是改后的
    const QStringList lstFiles = QDir(dir.path()).entryList(QDir::Files);
    QString strBackup;
    for (const QString& f : lstFiles) if (f.contains(QStringLiteral(".bak-"))) strBackup = f;
    REQUIRE_FALSE(strBackup.isEmpty());
    RecipeDoc before, after;
    REQUIRE(before.load(dir.path() + QLatin1Char('/') + strBackup, &strErr));
    REQUIRE(after.load(strPath, &strErr));
    const QString strKey = RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("斑点"));
    CHECK(before.mapParams.value(strKey).value(QStringLiteral("countMax")).toDouble() == doctest::Approx(3.0));
    CHECK(after.mapParams.value(strKey).value(QStringLiteral("countMax")).toDouble() == doctest::Approx(7.0));
    CHECK(after.strFlow == QStringLiteral("AA区圆角"));   // 别的字段原样

    // 没有改动：不备份、不存。
    // 20260926 ZJH P3 复查 R14：原先接着上面那份写，第二次调用与第一次几乎总在同一秒——备份名相同、已存在就不拷，
    // 重存的内容又与盘上一样，删掉 writePush 的「无改动早退」目录里照样是两个文件，断言平时为空。
    // 改用一份**还没有任何备份**的新文件，并比字节与修改时间：备份多一个、或文件被重写，都会红，与时钟无关
    QTemporaryDir dirEmpty;
    REQUIRE(dirEmpty.isValid());
    const QString strPathEmpty = dirEmpty.path() + QStringLiteral("/φ14.recipe.json");
    REQUIRE_MESSAGE(doc.save(strPathEmpty, &strErr), strErr.toStdString());
    QFile fileBefore(strPathEmpty);
    REQUIRE(fileBefore.open(QIODevice::ReadOnly));
    const QByteArray bytesBefore = fileBefore.readAll();
    fileBefore.close();
    const QDateTime mtimeBefore = QFileInfo(strPathEmpty).lastModified();
    PushPlan empty;
    empty.strPath = strPathEmpty;
    CHECK(writePush(empty, doc, &strErr));
    CHECK(QDir(dirEmpty.path()).entryList(QDir::Files) == QStringList{QStringLiteral("φ14.recipe.json")});   // 没有备份
    QFile fileAfter(strPathEmpty);
    REQUIRE(fileAfter.open(QIODevice::ReadOnly));
    CHECK(fileAfter.readAll() == bytesBefore);                                // 内容没动
    // 没被重存。兜底：系统时钟节拍内的重写修改时间可能不变，钉得住的是上面「没有备份」那一条
    CHECK(QFileInfo(strPathEmpty).lastModified() == mtimeBefore);

    CHECK(backupPathFor(QStringLiteral("a.recipe.json"), QDateTime(QDate(2026, 9, 26), QTime(13, 5, 7))) == QStringLiteral("a.recipe.json.bak-20260926-130507"));
    // 20260926 ZJH P3 复查 R14：两份同名配方（手拷不改 name）靠文件名分开；目录不写
    CHECK(pushTargetLabel(QStringLiteral("φ12"), QStringLiteral("D:/r/φ12_备用.recipe.json")) == QStringLiteral("φ12（φ12_备用.recipe.json）"));
    CHECK(pushTargetLabel(QString(), QStringLiteral("D:/r/φ12.recipe.json")) == QStringLiteral("φ12.recipe.json"));
}
