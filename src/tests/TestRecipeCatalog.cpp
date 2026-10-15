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
    // 20261015 ZJH Q13b：带一个空的 stations——方案库只认配方（.recipe.json 或带 stations 的整份方案），旁挂 JSON 不编号
    QString strJson = QStringLiteral("{\"name\": \"%1\", \"stations\": []").arg(strName);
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

TEST_CASE("RecipeCatalog: two files claiming one number with no owner record - neither keeps it, both are flagged with temporary numbers and reported") {
    // 20260914 ZJH 重号意味着 PLC 送来那个号时**有两份方案都自称是它**。静默挑一个就是在赌，
    // 赌错了就是拿错配方测错件。所以撞号的必须被标记，让界面能把它显示出来。
    // 20261015 ZJH Q13b 评审 A-C1 / B-C1：原来「文件名序在前的留住」——资源管理器拷出的副本排在原件前面，就是拷贝抢走原件的号。
    // 没有本机号归属记录可依时谁都不留：这个号暂停用，两份都用临时号、每次扫描都报
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRecipe(dir.path(), QStringLiteral("a.json"), QStringLiteral("甲"), 3);
    writeRecipe(dir.path(), QStringLiteral("b.json"), QStringLiteral("乙"), 3);   // 撞号

    QStringList lstErr;   // 20261015 ZJH 扫描说明
    const auto vec = scanRecipes(dir.path(), &lstErr);
    REQUIRE(vec.size() == 2);
    for (const auto& info : vec) {
        CHECK(info.bNoConflict);          // 20261015 ZJH 两份都标出来
        CHECK_FALSE(info.bExplicitNo);    // 20261015 ZJH 用的不是文件里写的号
        CHECK(info.nClaimedNo == 3);      // 20261015 ZJH 文件里写的号记着（说明里点名）
        CHECK(info.nRecipeNo != 3);       // 20261015 ZJH 关键：3 号暂停用，谁都不自称 3 号
    }
    CHECK(indexOfRecipeNo(vec, 3) < 0);   // 20261015 ZJH 按 3 号找不到任何一份（PLC 准备 3 号回「号不在方案库里」）
    // 20260914 ZJH 编号在整张表里唯一——这是 D4 对上位机的全部承诺，撞号之后也必须成立
    CHECK(vec[0].nRecipeNo != vec[1].nRecipeNo);
    REQUIRE(lstErr.size() == 1);          // 20261015 ZJH 一处撞号一条说明，点名两份文件
    CHECK(lstErr.first().contains(QStringLiteral("a.json")));
    CHECK(lstErr.first().contains(QStringLiteral("b.json")));
}

TEST_CASE("RecipeCatalog: with an owner record the original keeps its number even when an Explorer copy sorts first") {
    // 20261015 ZJH Q13b 评审 A-C1：资源管理器拷出的副本叫「a - 副本.json」，空格（0x20）排在「.」（0x2E）前面——按文件名先到先得就是拷贝抢号。
    // 本机号归属记录里 3 号归 a.json：它留住 3，拷贝用临时号、被标记、文件不改写
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRecipe(dir.path(), QStringLiteral("a.json"), QStringLiteral("甲"), 3);
    writeRecipe(dir.path(), QStringLiteral("a - 副本.json"), QStringLiteral("甲"), 3);   // 资源管理器的拷贝：排在原件前面
    QFile fCopy(dir.path() + QStringLiteral("/a - 副本.json"));                          // 20261015 ZJH 拷贝的原文（核对不被改写）
    REQUIRE(fCopy.open(QIODevice::ReadOnly));
    const QByteArray bytesCopy = fCopy.readAll();
    fCopy.close();
    QMap<int, QString> mapOwners;          // 20261015 ZJH 上一次扫描的归属
    mapOwners.insert(3, QStringLiteral("a.json"));
    QStringList lstErr;                    // 20261015 ZJH 扫描说明
    const auto vec = scanRecipes(dir.path(), &lstErr, mapOwners);
    REQUIRE(vec.size() == 2);
    REQUIRE(vec[0].strPath.endsWith(QStringLiteral("a - 副本.json")));   // 20261015 ZJH 拷贝确实排在前面
    const int nIdx = indexOfRecipeNo(vec, 3);                          // 20261015 ZJH 3 号是谁
    REQUIRE(nIdx >= 0);
    CHECK(vec[nIdx].strPath.endsWith(QStringLiteral("/a.json")));       // 20261015 ZJH 原件留住
    CHECK_FALSE(vec[nIdx].bNoConflict);
    CHECK(vec[0].bNoConflict);                                         // 20261015 ZJH 拷贝被标记、用临时号
    CHECK(vec[0].nClaimedNo == 3);
    CHECK(vec[0].nRecipeNo != 3);
    REQUIRE(lstErr.size() == 1);                                       // 20261015 ZJH 说明点名拷贝与原件
    CHECK(lstErr.first().contains(QStringLiteral("a - 副本.json")));
    CHECK(lstErr.first().contains(QStringLiteral("a.json")));
    // 20261015 ZJH 固化编号不写撞号的那一份（原来把临时号写进去、冲突从此看不见）
    QString strErr;
    REQUIRE(pinRecipeNumbers(vec, &strErr));
    REQUIRE(fCopy.open(QIODevice::ReadOnly));
    CHECK(fCopy.readAll() == bytesCopy);                               // 20261015 ZJH 一个字节都没变
    const QMap<int, QString> mapAfter = updatedRecipeOwners(mapOwners, vec);   // 20261015 ZJH 扫描后的归属记录
    CHECK(mapAfter.size() == 1);                                       // 20261015 ZJH 只有 3 号归 a.json：拷贝的临时号不记
    CHECK(mapAfter.value(3) == QStringLiteral("a.json"));
}

TEST_CASE("RecipeCatalog: owner record - a deleted recipe's number is not handed to a new file, and a file that lost its number key gets it back") {
    // 20261015 ZJH Q13b 评审 A-Q2：删掉的配方的号不再分给新文件（PLC 型号表里那一行回「号不在方案库里」，不换到一份不相干的新配方上）；
    // 号键被别的程序弄丢的那一份按记录还回原号（不漂）
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRecipe(dir.path(), QStringLiteral("b.json"), QStringLiteral("乙"));   // 号键丢了（记录里它是 2 号）
    writeRecipe(dir.path(), QStringLiteral("n.json"), QStringLiteral("新"));   // 新文件
    QMap<int, QString> mapOwners;          // 20261015 ZJH 记录：1 号 a.json（已删）、2 号 b.json
    mapOwners.insert(1, QStringLiteral("a.json"));
    mapOwners.insert(2, QStringLiteral("b.json"));
    const auto vec = scanRecipes(dir.path(), nullptr, mapOwners);
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].nRecipeNo == 2);          // 20261015 ZJH b.json 还回 2 号
    CHECK(vec[1].nRecipeNo == 3);          // 20261015 ZJH 新文件不拿删掉的 1 号
    // 20261015 ZJH 扫描后的记录：删掉的 1 号留着；b.json 2 号；新文件 3 号
    const QMap<int, QString> mapNew = updatedRecipeOwners(mapOwners, vec);
    CHECK(mapNew.value(1) == QStringLiteral("a.json"));
    CHECK(mapNew.value(2) == QStringLiteral("b.json"));
    CHECK(mapNew.value(3) == QStringLiteral("n.json"));
}

TEST_CASE("RecipeCatalog: 0 与负数不是合法型号，按「没写」处理") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRaw(dir.path(), QStringLiteral("a.json"), R"({"name":"甲","recipeNo":0,"stations":[]})");
    writeRaw(dir.path(), QStringLiteral("b.json"), R"({"name":"乙","recipeNo":-2,"stations":[]})");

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
    writeRaw(dir.path(), QStringLiteral("刹车盘示例.json"), R"({"recipeNo":7,"stations":[]})");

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

TEST_CASE("Q13b catalog: layout, calibration and other sidecar JSON files are not recipes and take no number") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRecipe(dir.path(), QStringLiteral("b.json"), QStringLiteral("乙"));
    writeRaw(dir.path(), QStringLiteral("a.layout.json"), R"({"screens":[]})");          // 20261015 ZJH 界面布局（名字排在前面：原来会把真配方挤成 2 号）
    writeRaw(dir.path(), QStringLiteral("a.calib.json"), R"({"points":[]})");            // 20261015 ZJH 标定表
    writeRaw(dir.path(), QStringLiteral("b.calib.json"), R"({"stations":[]})");          // 20261015 ZJH 旁挂文件里碰巧有 stations 数组：按后缀照样不进库
    writeRaw(dir.path(), QStringLiteral("a0.json"), R"({"name":"别的什么"})");          // 20261015 ZJH 既没有 flow 也没有 stations
    writeRaw(dir.path(), QStringLiteral("c.recipe.json"), R"({"name":"丙","flow":"F"})");   // 20261015 ZJH 配方格式
    QStringList lstErr;
    const auto vec = scanRecipes(dir.path(), &lstErr);
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].strName == QStringLiteral("乙"));
    CHECK(vec[0].nRecipeNo == 1);
    CHECK(vec[1].strName == QStringLiteral("丙"));
    CHECK(vec[1].nRecipeNo == 2);
    CHECK(lstErr.isEmpty());   // 20261015 ZJH 旁挂文件不是坏文件：不报
}

TEST_CASE("Q13b catalog: pinning reports the files it could not write and what it pinned") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRecipe(dir.path(), QStringLiteral("a.json"), QStringLiteral("甲"));
    writeRecipe(dir.path(), QStringLiteral("b.json"), QStringLiteral("乙"));
    auto vec = scanRecipes(dir.path());
    REQUIRE(vec.size() == 2);
    // 20261015 ZJH 第二份指向一个不存在的目录：写不进
    vec[1].strPath = dir.path() + QStringLiteral("/nope/b.json");
    QString strErr;
    QStringList lstFailed;
    QStringList lstPinned;
    CHECK_FALSE(pinRecipeNumbers(vec, &strErr, &lstFailed, &lstPinned));
    REQUIRE(lstFailed.size() == 1);
    CHECK(lstFailed.first() == vec[1].strPath);
    REQUIRE(lstPinned.size() == 1);
    CHECK(lstPinned.first().contains(QStringLiteral("a.json")));
    const auto again = scanRecipes(dir.path());
    REQUIRE(again.size() == 2);
    CHECK(again[0].bExplicitNo);    // 20261015 ZJH 写进去了
    CHECK_FALSE(again[1].bExplicitNo);
}

TEST_CASE("Q13b startup recipes: default first, then last, then nothing; missing files fall through; the store round-trips") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRecipe(dir.path(), QStringLiteral("a.json"), QStringLiteral("甲"));
    writeRecipe(dir.path(), QStringLiteral("b.json"), QStringLiteral("乙"));
    const QString strStore = dir.path() + QStringLiteral("/config/recipes.json");
    RecipeStartup st;
    QString strErr;
    REQUIRE(readRecipeStartup(strStore, &st, &strErr));   // 20261015 ZJH 没有这份配置：都空
    CHECK(st.strDefaultFile.isEmpty());
    CHECK(resolveStartupRecipe(dir.path(), st).isEmpty());
    st.strLastFile = QStringLiteral("b.json");
    CHECK(QFileInfo(resolveStartupRecipe(dir.path(), st)).fileName() == QStringLiteral("b.json"));
    st.strDefaultFile = QStringLiteral("a.json");
    CHECK(QFileInfo(resolveStartupRecipe(dir.path(), st)).fileName() == QStringLiteral("a.json"));   // 20261015 ZJH 缺省优先
    st.strDefaultFile = QStringLiteral("gone.json");
    CHECK(QFileInfo(resolveStartupRecipe(dir.path(), st)).fileName() == QStringLiteral("b.json"));   // 20261015 ZJH 缺省那份不在了：退到上次
    REQUIRE(writeRecipeStartup(strStore, st, &strErr));   // 20261015 ZJH config 目录不在也能写
    RecipeStartup back;
    REQUIRE(readRecipeStartup(strStore, &back, &strErr));
    CHECK(back.strDefaultFile == QStringLiteral("gone.json"));
    CHECK(back.strLastFile == QStringLiteral("b.json"));
    writeRaw(dir.path() + QStringLiteral("/config"), QStringLiteral("recipes.json"), "{ broken");
    CHECK_FALSE(readRecipeStartup(strStore, &back, &strErr));
    CHECK_FALSE(strErr.isEmpty());
}

TEST_CASE("Q13b review A-M9: a .recipe.json without flow is reported, not silently dropped; a newer-format file is not rewritten by pinning") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRaw(dir.path(), QStringLiteral("x.recipe.json"), R"({"name":"坏配方"})");          // 20261015 ZJH 名字是配方、却没写流程
    writeRaw(dir.path(), QStringLiteral("n.json"), R"({"name":"新版本存的","stations":[],"version":99})");   // 20261015 ZJH 更新版本的程序存的
    QStringList lstErr;
    auto vec = scanRecipes(dir.path(), &lstErr);
    REQUIRE(lstErr.size() == 1);
    CHECK(lstErr.first().contains(QStringLiteral("x.recipe.json")));
    REQUIRE(vec.size() == 1);
    QString strErr;
    QStringList lstFailed;
    CHECK_FALSE(pinRecipeNumbers(vec, &strErr, &lstFailed));   // 20261015 ZJH B-Q5：更新版本存的不改写（算写不进）
    REQUIRE(lstFailed.size() == 1);
    CHECK(lstFailed.first().endsWith(QStringLiteral("n.json")));
}

TEST_CASE("Q13b review A-M7: startup candidates with path parts, sidecar names, directories or non-recipes fall through; a present but broken file is returned; owners round-trip") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeRecipe(dir.path(), QStringLiteral("b.json"), QStringLiteral("乙"));
    writeRaw(dir.path(), QStringLiteral("other.json"), R"({"name":"不是配方"})");   // 20261015 ZJH 既没 flow 也没 stations
    writeRaw(dir.path(), QStringLiteral("bad.json"), "{ broken");                   // 20261015 ZJH 坏文件
    QDir(dir.path()).mkdir(QStringLiteral("sub.json"));                             // 20261015 ZJH 一个叫 xxx.json 的目录
    QDir(dir.path()).mkdir(QStringLiteral("nested"));                               // 20261015 ZJH 子目录里真有一份配方
    writeRecipe(dir.path() + QStringLiteral("/nested"), QStringLiteral("c.json"), QStringLiteral("丙"));
    writeRaw(dir.path(), QStringLiteral("a.layout.json"), R"({"stations":[]})");   // 20261015 ZJH 真有的旁挂文件（碰巧有 stations）
    RecipeStartup st;
    st.strLastFile = QStringLiteral("b.json");
    QStringList lstSkipped;
    for (const QString& strBad : {QStringLiteral("../b.json"), QStringLiteral("sub/b.json"), QStringLiteral("nested/c.json"), QStringLiteral("a.layout.json"),
                                  QStringLiteral("sub.json"), QStringLiteral("other.json"), QStringLiteral("gone.json")}) {
        INFO("default ", strBad.toStdString());
        st.strDefaultFile = strBad;
        lstSkipped.clear();
        CHECK(QFileInfo(resolveStartupRecipe(dir.path(), st, &lstSkipped)).fileName() == QStringLiteral("b.json"));   // 20261015 ZJH 往下退到上次
        CHECK(lstSkipped.size() == 1);   // 20261015 ZJH 说了为什么不认
    }
    st.strDefaultFile = QStringLiteral("bad.json");   // 20261015 ZJH 在、但坏了：交回去（装载那一步报出错，不悄悄换下一份）
    CHECK(QFileInfo(resolveStartupRecipe(dir.path(), st)).fileName() == QStringLiteral("bad.json"));
    // 20261015 ZJH 号归属记录往返
    st.mapOwners.insert(3, QStringLiteral("b.json"));
    st.mapOwners.insert(7, QStringLiteral("gone.json"));
    const QString strStore = dir.path() + QStringLiteral("/config/recipes.json");
    QString strErr;
    REQUIRE(writeRecipeStartup(strStore, st, &strErr));
    RecipeStartup back;
    REQUIRE(readRecipeStartup(strStore, &back, &strErr));
    CHECK(back.mapOwners == st.mapOwners);
}
