// 20260914 ZJH M1-T2（D4：方案编号制）：方案库的扫描与编号。
//
// 这一层为什么要测到这个密度：`recipeNo` 是**上位机换型号与方案的一一对应关系**。PLC 送来「切到 3 号」，
// 这里答错一个数，产线就拿着错的配方去测错的件——那是会流出不良品的错，不是界面瑕疵。
// 尤其是重号与"新增方案不许挤走别人的号"这两条，靠跑一遍看看是验不出来的（要恰好构造出撞号的目录）。
//
// 本文件只依赖 QtCore + vision，测试进程只有 QCoreApplication 也能跑。
#include <doctest/doctest.h>

#include "RecipeCatalog.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

using namespace quartz::vision;

namespace {

// 20260914 ZJH 往临时目录写一份最小方案。只写 name/recipeNo 两个键——本层只读"名片"，
// 不解析工位与流程，用例不必为了测编号去拼一份完整的合法方案
void writeRecipe(const QString& strDir, const QString& strFile, const QString& strName, int nRecipeNo = 0) {
    QFile f(strDir + QLatin1Char('/') + strFile);
    REQUIRE(f.open(QIODevice::WriteOnly));
    QString strJson = QStringLiteral("{\"name\": \"%1\"").arg(strName);
    if (nRecipeNo > 0) strJson += QStringLiteral(", \"recipeNo\": %1").arg(nRecipeNo);
    strJson += QStringLiteral("}");
    f.write(strJson.toUtf8());
    f.close();
}

void writeRaw(const QString& strDir, const QString& strFile, const QByteArray& content) {
    QFile f(strDir + QLatin1Char('/') + strFile);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(content);
    f.close();
}

}   // namespace

TEST_CASE("RecipeCatalog: 全都没写编号时，按文件名序从 1 起编") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    // 20260914 ZJH 故意让文件名序与写入序不同：要验的是"按文件名排"，不是"按我写进去的顺序排"
    writeRecipe(dir.path(), QStringLiteral("c.json"), QStringLiteral("丙"));
    writeRecipe(dir.path(), QStringLiteral("a.json"), QStringLiteral("甲"));
    writeRecipe(dir.path(), QStringLiteral("b.json"), QStringLiteral("乙"));

    const auto vec = scanRecipes(dir.path());
    REQUIRE(vec.size() == 3);
    CHECK(vec[0].strName == QStringLiteral("甲"));
    CHECK(vec[0].nRecipeNo == 1);
    CHECK(vec[1].strName == QStringLiteral("乙"));
    CHECK(vec[1].nRecipeNo == 2);
    CHECK(vec[2].strName == QStringLiteral("丙"));
    CHECK(vec[2].nRecipeNo == 3);
    for (const auto& info : vec) {
        CHECK_FALSE(info.bExplicitNo);   // 都是自动补的
        CHECK_FALSE(info.bNoConflict);
    }
}

TEST_CASE("RecipeCatalog: 显式编号占住自己那个号，自动号绕开它") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRecipe(dir.path(), QStringLiteral("a.json"), QStringLiteral("甲"));                 // 没写号
    writeRecipe(dir.path(), QStringLiteral("b.json"), QStringLiteral("乙"), 1);              // 显式 1
    writeRecipe(dir.path(), QStringLiteral("c.json"), QStringLiteral("丙"));                 // 没写号

    const auto vec = scanRecipes(dir.path());
    REQUIRE(vec.size() == 3);
    // 20260914 ZJH 乙 钉死在 1；甲 是表里第一条但 1 号已被占，只能拿 2；丙 拿 3
    CHECK(vec[1].strName == QStringLiteral("乙"));
    CHECK(vec[1].nRecipeNo == 1);
    CHECK(vec[1].bExplicitNo);
    CHECK(vec[0].strName == QStringLiteral("甲"));
    CHECK(vec[0].nRecipeNo == 2);
    CHECK(vec[2].nRecipeNo == 3);
}

TEST_CASE("RecipeCatalog: 新增一份方案不许挤走别人的显式号") {
    // 20260914 ZJH 这一条守的是 D4 的核心承诺。用户在方案里手写 recipeNo 就是为了钉住"这份方案永远是
    // 5 号"，PLC 那头的型号表照着它写。若新增一份排在前面的方案能把 5 号抢走，等于新增操作**悄悄改了
    // 产线的对应关系**，而且改的是别人那一份——出事时根本想不到是这里。
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRecipe(dir.path(), QStringLiteral("z.json"), QStringLiteral("老方案"), 5);

    auto before = scanRecipes(dir.path());
    REQUIRE(before.size() == 1);
    CHECK(before[0].nRecipeNo == 5);

    // 现在新增一份文件名排在它前面的方案
    writeRecipe(dir.path(), QStringLiteral("a.json"), QStringLiteral("新方案"));
    const auto after = scanRecipes(dir.path());
    REQUIRE(after.size() == 2);
    const int nIdxOld = indexOfRecipeNo(after, 5);
    REQUIRE(nIdxOld >= 0);
    CHECK(after[nIdxOld].strName == QStringLiteral("老方案"));   // 5 号还是它
    // 新方案拿 1（最小的空号），没有去动 5
    const int nIdxNew = indexOfRecipeNo(after, 1);
    REQUIRE(nIdxNew >= 0);
    CHECK(after[nIdxNew].strName == QStringLiteral("新方案"));
}

TEST_CASE("RecipeCatalog: 撞号时先来的留住，后来的降级并被标记出来") {
    // 20260914 ZJH 重号意味着 PLC 送来那个号时**有两份方案都自称是它**。静默挑一个就是在赌，
    // 赌错了就是拿错配方测错件。所以后来的那条必须被标记，让界面能把它显示出来
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRecipe(dir.path(), QStringLiteral("a.json"), QStringLiteral("甲"), 3);
    writeRecipe(dir.path(), QStringLiteral("b.json"), QStringLiteral("乙"), 3);   // 撞号

    const auto vec = scanRecipes(dir.path());
    REQUIRE(vec.size() == 2);
    // 先来的（文件名序在前）留住 3
    CHECK(vec[0].strName == QStringLiteral("甲"));
    CHECK(vec[0].nRecipeNo == 3);
    CHECK(vec[0].bExplicitNo);
    CHECK_FALSE(vec[0].bNoConflict);
    // 后来的降级成自动号，且**被标记**
    CHECK(vec[1].strName == QStringLiteral("乙"));
    CHECK(vec[1].bNoConflict);
    CHECK_FALSE(vec[1].bExplicitNo);
    CHECK(vec[1].nRecipeNo != 3);      // 关键：不再是 3，两份方案不会同时自称 3 号
    CHECK(vec[1].nRecipeNo == 1);      // 1 是最小的空号（3 被占）
    // 20260914 ZJH 编号在整张表里唯一——这是 D4 对上位机的全部承诺，撞号之后也必须成立
    CHECK(vec[0].nRecipeNo != vec[1].nRecipeNo);
}

TEST_CASE("RecipeCatalog: 0 与负数不是合法型号，按「没写」处理") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRaw(dir.path(), QStringLiteral("a.json"), R"({"name":"甲","recipeNo":0})");
    writeRaw(dir.path(), QStringLiteral("b.json"), R"({"name":"乙","recipeNo":-2})");

    const auto vec = scanRecipes(dir.path());
    REQUIRE(vec.size() == 2);
    // 20260914 ZJH 原样留着会让 PLC 去问一个负数/零，那是永远匹配不上的型号——等于这份方案换不了型，
    // 而用户从界面上看不出任何异常。当成"没写"补一个合法号才是能用的行为
    CHECK(vec[0].nRecipeNo == 1);
    CHECK(vec[1].nRecipeNo == 2);
    CHECK_FALSE(vec[0].bExplicitNo);
    CHECK_FALSE(vec[1].bExplicitNo);
}

TEST_CASE("RecipeCatalog: 没写 name 时退回文件名，不留空条目") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRaw(dir.path(), QStringLiteral("刹车盘示例.json"), R"({"recipeNo":7})");

    const auto vec = scanRecipes(dir.path());
    REQUIRE(vec.size() == 1);
    // 20260914 ZJH 空着不行：下拉菜单里会出现一条没有字的项，用户既选不了也不知道那是什么
    CHECK(vec[0].strName == QStringLiteral("刹车盘示例"));
    CHECK(vec[0].nRecipeNo == 7);
}

TEST_CASE("RecipeCatalog: 一份坏方案不让整个列表打不开，但原因要报出来") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRecipe(dir.path(), QStringLiteral("a.json"), QStringLiteral("好的"));
    writeRaw(dir.path(), QStringLiteral("b.json"), R"({"name":"坏的",})");   // 多一个逗号
    writeRecipe(dir.path(), QStringLiteral("c.json"), QStringLiteral("也好的"));

    QStringList lstErrors;
    const auto vec = scanRecipes(dir.path(), &lstErrors);
    // 20260914 ZJH 两份好的照常出现，编号连续——坏的那份不占号
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].strName == QStringLiteral("好的"));
    CHECK(vec[0].nRecipeNo == 1);
    CHECK(vec[1].strName == QStringLiteral("也好的"));
    CHECK(vec[1].nRecipeNo == 2);
    // 20260914 ZJH 但**不能静默跳过**：用户会以为文件丢了去翻备份，而其实只是少了一个逗号。
    // 报错里要点名是哪个文件，并且带上位置——方案 JSON 常常是手改坏的
    REQUIRE(lstErrors.size() == 1);
    CHECK(lstErrors[0].contains(QStringLiteral("b.json")));
    CHECK(lstErrors[0].contains(QStringLiteral("位置")));
}

TEST_CASE("RecipeCatalog: 目录不存在返回空表并说明，不是崩也不是静默") {
    QStringList lstErrors;
    const auto vec = scanRecipes(QStringLiteral("E:/这个目录一定不存在/quartz-recipes"), &lstErrors);
    CHECK(vec.isEmpty());
    // 20260914 ZJH 空表与"目录没了"在界面上长得一样，而后者用户该知道
    REQUIRE(lstErrors.size() == 1);
    CHECK(lstErrors[0].contains(QStringLiteral("不存在")));
}

TEST_CASE("RecipeCatalog: indexOfRecipeNo 找不到返回 -1 而不是 0") {
    QVector<RecipeInfo> vec;
    RecipeInfo a; a.strName = QStringLiteral("甲"); a.nRecipeNo = 2; vec.push_back(a);
    CHECK(indexOfRecipeNo(vec, 2) == 0);
    // 20260914 ZJH 返回 0 会让调用方拿到第一份方案——PLC 问一个不存在的型号，机器却切到了第一份配方开跑，
    // 这是最糟的失败方式（它看起来成功了）。必须是一个不可能被当成下标用的值
    CHECK(indexOfRecipeNo(vec, 99) == -1);
    CHECK(indexOfRecipeNo({}, 1) == -1);
}

// 20260922 ZJH **配方层**（用户 09-22：「流程是流程配方是配方」）。目录扫描要能分清两种文件，
// 而且**老格式一份都不能丢**——用户现场那 10 份整份方案必须照旧出现在下拉里
TEST_CASE("方案目录: 分得清整份方案与配方，流程文档不进下拉") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    auto write = [&](const QString& strFile, const QByteArray& json) {
        QFile f(dir.path() + QLatin1Char('/') + strFile);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(json);
    };

    write(QStringLiteral("01老方案.json"), R"({"name":"老方案","stations":[]})");
    write(QStringLiteral("02φ8小件.recipe.json"), R"({"name":"φ8 小件","flow":"AA区圆角","params":{}})");
    write(QStringLiteral("03AA区圆角.flow.json"), R"({"name":"AA区圆角","stations":[]})");

    QStringList lstErrs;
    const auto vec = scanRecipes(dir.path(), &lstErrs);

    // ① 流程文档不进换型下拉。它落进 recipes/ 只是放错地方，不是坏文件——所以静默跳过、不报错
    CHECK(vec.size() == 2);
    CHECK(lstErrs.isEmpty());

    // ② 老的整份方案照旧在，strFlow 为空 = 直接 load 就能跑
    REQUIRE(vec.size() == 2);
    CHECK(vec.at(0).strName == QStringLiteral("老方案"));
    CHECK(vec.at(0).strFlow.isEmpty());

    // ③ 配方认出来了，并记着它挂在哪条流程上
    CHECK(vec.at(1).strName == QStringLiteral("φ8 小件"));
    CHECK(vec.at(1).strFlow == QStringLiteral("AA区圆角"));

    // ④ 编号规则对两种一视同仁（都是按文件名顺序自动补）
    CHECK(vec.at(0).nRecipeNo == 1);
    CHECK(vec.at(1).nRecipeNo == 2);
}

TEST_CASE("方案目录: 配方没写 name 时，下拉里不能显示成「xxx.recipe」") {
    // completeBaseName() 只去掉**最后一个**扩展名，对 "φ8小件.recipe.json" 给出 "φ8小件.recipe"。
    // 现场手工拷一份文件改个名当新配方是很自然的操作，忘了改里面的 name 就会撞上这条
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QFile f(dir.path() + QStringLiteral("/手工拷的.recipe.json"));
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(R"({"flow":"AA区圆角","params":{}})");
    f.close();

    const auto vec = scanRecipes(dir.path());
    REQUIRE(vec.size() == 1);
    CHECK(vec.at(0).strName == QStringLiteral("手工拷的"));
    CHECK_FALSE(vec.at(0).strName.endsWith(QStringLiteral(".recipe")));
}
