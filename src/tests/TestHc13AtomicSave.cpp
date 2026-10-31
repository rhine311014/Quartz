// 20261021 ZJH HC13-P1（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R1-1…R1-4）：
// 方案 / 配方 / 流程原子写、留 .bak、读坏了退 .bak。只依赖 QtCore + vision，QCoreApplication 下可跑。
// 为什么这几条非测不可：原子写的价值全在「失败的那条路」上——写到一半断电、目标只读、主文件被截断——顺利路径怎么写都是绿的
#include <doctest/doctest.h>

#include "AtomicFile.h"
#include "FileFormat.h"
#include "PluginHost.h"
#include "RecipeDoc.h"
#include "Solution.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

using namespace quartz::vision;

namespace {

// 20261021 ZJH 真插件注册表（合成配方要按规格补齐节点参数）
ToolRegistry& hc13Registry() {
    static ToolRegistry s_registry;   // 20261021 ZJH 进程内一份
    static bool s_bLoaded = false;    // 20261021 ZJH 只加载一次
    if (!s_bLoaded) {
        PluginHost host;   // 20261021 ZJH 插件宿主
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261021 ZJH 读一个文件的全部字节（不在 = 空）
QByteArray readAll(const QString& strPath) {
    QFile f(strPath);                                    // 20261021 ZJH 文件
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();   // 20261021 ZJH 打不开 = 空
}

// 20261021 ZJH 直接覆盖写（模拟断电截断 / 人为改坏）
void clobber(const QString& strPath, const QByteArray& bytes) {
    QFile f(strPath);                                    // 20261021 ZJH 文件
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));   // 20261021 ZJH 必须能写
    f.write(bytes);                                      // 20261021 ZJH 写入
}

// 20261021 ZJH 把一个文件截成前一半（断电留下的半截 JSON）
void truncateHalf(const QString& strPath) {
    const QByteArray ba = readAll(strPath);   // 20261021 ZJH 原内容
    REQUIRE(ba.size() > 10);                  // 20261021 ZJH 夹具前提：有内容
    clobber(strPath, ba.left(ba.size() / 2));  // 20261021 ZJH 留前一半
}

// 20261021 ZJH 一份最小流程骨架（一个工位、两个真算子节点），同 TestRecipeDoc 的夹具
Solution makeFlow(const QString& strName) {
    Solution sol;                 // 20261021 ZJH 流程文档
    sol.strName = strName;        // 20261021 ZJH 流程名
    StationDef st;                // 20261021 ZJH 工位
    st.strName = QStringLiteral("工位1");
    FlowNode src;                 // 20261021 ZJH 图像源
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    FlowNode match;               // 20261021 ZJH 匹配
    match.strName = QStringLiteral("轮廓匹配");
    match.strType = QStringLiteral("ShapeMatch");
    match.params.set(QStringLiteral("minScore"), 0.5);
    st.flow.nodes << src << match;
    sol.stations << st;
    return sol;
}

// 20261021 ZJH 一份挂在 strFlow 上的配方
RecipeDoc makeRecipe(const QString& strName, const QString& strFlow, double dMinScore) {
    RecipeDoc doc;                // 20261021 ZJH 配方
    doc.strName = strName;
    doc.strFlow = strFlow;
    quartz::abi::ParamSet ps;     // 20261021 ZJH 节点参数
    ps.set(QStringLiteral("minScore"), dMinScore);
    doc.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("轮廓匹配")), ps);   // 20261021 ZJH 扁平键「工位/节点」
    return doc;
}

// 20261021 ZJH 取工位 1 轮廓匹配的 minScore（取不到 = -1）
double minScoreOf(const Solution& sol) {
    for (const StationDef& st : sol.stations) {
        for (const FlowNode& n : st.flow.nodes) {
            if (n.strName == QStringLiteral("轮廓匹配")) return n.params.value(QStringLiteral("minScore")).toDouble();   // 20261021 ZJH 找到
        }
    }
    return -1.0;   // 20261021 ZJH 没有
}

}   // namespace

TEST_CASE("HC13-atomic-write: new file, backup of the previous version, no backup when not asked") {
    QTemporaryDir dir;                                            // 20261021 ZJH 临时目录
    REQUIRE(dir.isValid());
    const QString strPath = dir.path() + QStringLiteral("/sub/a.json");   // 20261021 ZJH 目录还不存在：要自己建
    QString strErr;                                               // 20261021 ZJH 原因
    REQUIRE(quartz::foundation::writeFileAtomic(strPath, "v1", true, &strErr));
    CHECK(readAll(strPath) == QByteArray("v1"));                  // 20261021 ZJH 新文件内容对
    CHECK_FALSE(QFile::exists(quartz::foundation::backupPathOf(strPath)));   // 20261021 ZJH 第一次没有上一版：不留 bak
    REQUIRE(quartz::foundation::writeFileAtomic(strPath, "v2", true, &strErr));
    CHECK(readAll(strPath) == QByteArray("v2"));                  // 20261021 ZJH 替换了
    CHECK(readAll(quartz::foundation::backupPathOf(strPath)) == QByteArray("v1"));   // 20261021 ZJH bak 是上一版
    REQUIRE(quartz::foundation::writeFileAtomic(strPath, "v3", false, &strErr));
    CHECK(readAll(strPath) == QByteArray("v3"));                  // 20261021 ZJH 替换了
    CHECK(readAll(quartz::foundation::backupPathOf(strPath)) == QByteArray("v1"));   // 20261021 ZJH 不要备份：旧 bak 不动
}

TEST_CASE("HC13-atomic-write: a failed write leaves the target untouched") {
    QTemporaryDir dir;                                            // 20261021 ZJH 临时目录
    REQUIRE(dir.isValid());
    QString strErr;                                               // 20261021 ZJH 原因
    SUBCASE("parent path is a file") {
        clobber(dir.path() + QStringLiteral("/blocker"), "x");     // 20261021 ZJH 一个普通文件占住目录名
        CHECK_FALSE(quartz::foundation::writeFileAtomic(dir.path() + QStringLiteral("/blocker/a.json"), "v1", true, &strErr));
        CHECK_FALSE(strErr.isEmpty());                            // 20261021 ZJH 说了原因
    }
    SUBCASE("read-only target") {
        const QString strPath = dir.path() + QStringLiteral("/ro.json");   // 20261021 ZJH 目标
        clobber(strPath, "old");                                  // 20261021 ZJH 原内容
        REQUIRE(QFile::setPermissions(strPath, QFileDevice::ReadOwner | QFileDevice::ReadUser));   // 20261021 ZJH 只读
        const bool bOk = quartz::foundation::writeFileAtomic(strPath, "new", true, &strErr);   // 20261021 ZJH 替换只读文件：系统拒
        QFile::setPermissions(strPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);       // 20261021 ZJH 先还原（临时目录要删得掉）
        CHECK_FALSE(bOk);                                         // 20261021 ZJH 失败
        CHECK(readAll(strPath) == QByteArray("old"));             // 20261021 ZJH 目标一字不动
        CHECK_FALSE(strErr.isEmpty());                            // 20261021 ZJH 说了原因
    }
}

TEST_CASE("HC13-solution-save-keeps-bak: Solution::save leaves the previous version as .bak") {
    QTemporaryDir dir;                                            // 20261021 ZJH 临时目录
    REQUIRE(dir.isValid());
    const QString strPath = dir.path() + QStringLiteral("/line.json");   // 20261021 ZJH 方案文件
    Solution sol = Solution::makeEmpty(QStringLiteral("第一版"));        // 20261021 ZJH 第一版
    QString strErr;
    REQUIRE(sol.save(strPath, &strErr));
    sol.strName = QStringLiteral("第二版");                       // 20261021 ZJH 改名再存
    sol.markDirty();
    REQUIRE(sol.save(strPath, &strErr));
    CHECK_FALSE(sol.isDirty());                                   // 20261021 ZJH 存好清脏
    Solution fromBak;                                             // 20261021 ZJH 读 bak
    REQUIRE(fromBak.load(quartz::foundation::backupPathOf(strPath), &strErr));
    CHECK(fromBak.strName == QStringLiteral("第一版"));           // 20261021 ZJH bak 是上一版
    Solution fromMain;                                            // 20261021 ZJH 读主文件
    REQUIRE(fromMain.load(strPath, &strErr));
    CHECK(fromMain.strName == QStringLiteral("第二版"));          // 20261021 ZJH 主文件是新版
}

TEST_CASE("HC13-load-falls-back-to-bak: a truncated plain solution loads from its backup, marked dirty") {
    QTemporaryDir dir;                                            // 20261021 ZJH 临时目录
    REQUIRE(dir.isValid());
    const QString strPath = dir.path() + QStringLiteral("/line.json");   // 20261021 ZJH 方案文件
    const QString strFlowDir = flowDirOf(dir.path());             // 20261021 ZJH 流程目录（整份方案用不到）
    Solution sol = Solution::makeEmpty(QStringLiteral("第一版"));
    QString strErr;
    REQUIRE(sol.save(strPath, &strErr));
    sol.strName = QStringLiteral("第二版");
    REQUIRE(sol.save(strPath, &strErr));                          // 20261021 ZJH bak = 第一版
    truncateHalf(strPath);                                        // 20261021 ZJH 主文件断电截断
    SUBCASE("fallback allowed") {
        Solution out;                                             // 20261021 ZJH 读出来的
        QStringList lstRecovered;                                 // 20261021 ZJH 退备份的说明
        REQUIRE(loadSolutionFile(strPath, strFlowDir, hc13Registry(), &out, &strErr, nullptr, &lstRecovered));
        CHECK(out.strName == QStringLiteral("第一版"));           // 20261021 ZJH 用的是备份
        CHECK(out.isDirty());                                     // 20261021 ZJH 置脏：下次存盘修好主文件
        REQUIRE(lstRecovered.size() == 1);                        // 20261021 ZJH 一句说明
        CHECK(lstRecovered.first().contains(QStringLiteral("line.json")));   // 20261021 ZJH 点名是哪个文件
    }
    SUBCASE("fallback not asked (interactive reads)") {
        Solution out;                                             // 20261021 ZJH 读出来的
        CHECK_FALSE(loadSolutionFile(strPath, strFlowDir, hc13Registry(), &out, &strErr));   // 20261021 ZJH 原样报错
        CHECK_FALSE(strErr.isEmpty());
    }
    SUBCASE("Solution::loadWithBackup directly") {
        Solution out;                                             // 20261021 ZJH 读出来的
        bool bUsedBak = false;                                    // 20261021 ZJH 用没用备份
        REQUIRE(out.loadWithBackup(strPath, &bUsedBak, &strErr));
        CHECK(bUsedBak);
        CHECK(out.strName == QStringLiteral("第一版"));
        CHECK(out.isDirty());
        CHECK_FALSE(strErr.isEmpty());                            // 20261021 ZJH 主文件坏的原因交回来
    }
}

TEST_CASE("HC13-load-too-new-no-fallback: a newer-format file is not treated as corrupt") {
    QTemporaryDir dir;                                            // 20261021 ZJH 临时目录
    REQUIRE(dir.isValid());
    const QString strPath = dir.path() + QStringLiteral("/line.json");   // 20261021 ZJH 方案文件
    Solution sol = Solution::makeEmpty(QStringLiteral("旧版"));
    QString strErr;
    REQUIRE(sol.save(strPath, &strErr));
    REQUIRE(sol.save(strPath, &strErr));                          // 20261021 ZJH 有 bak
    QJsonObject o = sol.toJson();                                 // 20261021 ZJH 改成更新版本存的
    o.insert(QStringLiteral("version"), kFileFormatVersion + 1);
    clobber(strPath, QJsonDocument(o).toJson());
    Solution out;                                                 // 20261021 ZJH 读出来的
    QStringList lstRecovered;                                     // 20261021 ZJH 退备份的说明
    CHECK_FALSE(loadSolutionFile(strPath, flowDirOf(dir.path()), hc13Registry(), &out, &strErr, nullptr, &lstRecovered));
    CHECK(lstRecovered.isEmpty());                                // 20261021 ZJH 没退备份
    CHECK(strErr.contains(QString::number(kFileFormatVersion + 1)));   // 20261021 ZJH 报的是「格式版本更新」那句
    bool bUsedBak = true;                                         // 20261021 ZJH 直接调也一样
    CHECK_FALSE(out.loadWithBackup(strPath, &bUsedBak, &strErr));
    CHECK_FALSE(bUsedBak);
}

// 20261021 ZJH 评审 A-I3：不存在 / 打不开不是损坏——不退备份（退了就是悄悄跑旧参数；流程没拷过来时也不能被旁边的 .bak 静默复活）
TEST_CASE("HC13-load-missing-no-fallback: a missing main file or missing flow file is reported, not replaced by its backup") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QString strErr;
    const QString strPath = dir.path() + QStringLiteral("/line.json");   // 20261021 ZJH 方案文件
    Solution sol = Solution::makeEmpty(QStringLiteral("旧版"));
    REQUIRE(sol.save(strPath, &strErr));
    REQUIRE(sol.save(strPath, &strErr));                           // 20261021 ZJH 有 bak
    REQUIRE(QFile::remove(strPath));                               // 20261021 ZJH 主文件没了（被删 / 改名）
    Solution out;
    QStringList lstRecovered;
    CHECK_FALSE(loadSolutionFile(strPath, flowDirOf(dir.path()), hc13Registry(), &out, &strErr, nullptr, &lstRecovered));
    CHECK(lstRecovered.isEmpty());
    bool bUsedBak = true;
    CHECK_FALSE(out.loadWithBackup(strPath, &bUsedBak, &strErr));
    CHECK_FALSE(bUsedBak);
    // 20261021 ZJH 配方要的流程文件没拷过来、旁边留着一份 .flow.json.bak：照样报「流程读不了」
    const QString strFlowDir = flowDirOf(dir.path());
    REQUIRE(QDir().mkpath(strFlowDir));
    const QString strFlowPath = strFlowDir + QLatin1Char('/') + RecipeDoc::flowFileName(QStringLiteral("AA区圆角"));
    Solution flow = makeFlow(QStringLiteral("AA区圆角"));
    REQUIRE(flow.save(strFlowPath, &strErr));
    REQUIRE(flow.save(strFlowPath, &strErr));                      // 20261021 ZJH 流程有 bak
    REQUIRE(QFile::remove(strFlowPath));                           // 20261021 ZJH 流程本体没了
    const QString strRecipePath = dir.path() + QStringLiteral("/小件.recipe.json");
    RecipeDoc recipe = makeRecipe(QStringLiteral("小件"), QStringLiteral("AA区圆角"), 0.66);
    REQUIRE(recipe.save(strRecipePath, &strErr));
    CHECK_FALSE(loadSolutionFile(strRecipePath, strFlowDir, hc13Registry(), &out, &strErr, nullptr, &lstRecovered));
    CHECK(strErr.contains(QStringLiteral("AA区圆角")));            // 20261021 ZJH 点名要的流程
    CHECK(lstRecovered.isEmpty());
}

// 20261021 ZJH 评审 A-I4 / B-m3：从备份恢复后的修复性存盘不能把好备份盖成坏文件的拷贝
TEST_CASE("HC13-repair-save-keeps-good-bak: saving after a recovery keeps the good backup when the main file is unreadable") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strPath = dir.path() + QStringLiteral("/line.json");   // 20261021 ZJH 方案文件
    QString strErr;
    Solution sol = Solution::makeEmpty(QStringLiteral("第一版"));
    REQUIRE(sol.save(strPath, &strErr));
    sol.strName = QStringLiteral("第二版");
    REQUIRE(sol.save(strPath, &strErr));                           // 20261021 ZJH bak = 第一版
    truncateHalf(strPath);                                         // 20261021 ZJH 主文件坏了
    Solution out;
    bool bUsedBak = false;
    REQUIRE(out.loadWithBackup(strPath, &bUsedBak, &strErr));
    REQUIRE(bUsedBak);
    REQUIRE(out.save(strPath, &strErr));                           // 20261021 ZJH 修复性存盘：主文件 = 第一版
    Solution fromBak;
    REQUIRE(fromBak.load(quartz::foundation::backupPathOf(strPath), &strErr));   // 20261021 ZJH bak 还是好的（没被坏文件盖掉）
    CHECK(fromBak.strName == QStringLiteral("第一版"));
    Solution fromMain;
    REQUIRE(fromMain.load(strPath, &strErr));
    CHECK(fromMain.strName == QStringLiteral("第一版"));
    CHECK_FALSE(QFile::exists(quartz::foundation::backupPathOf(strPath) + QStringLiteral(".tmp")));   // 20261021 ZJH 临时名不残留
}

TEST_CASE("HC13-load-both-bad: main and backup both corrupt reports the main file's reason") {
    QTemporaryDir dir;                                            // 20261021 ZJH 临时目录
    REQUIRE(dir.isValid());
    const QString strPath = dir.path() + QStringLiteral("/line.json");   // 20261021 ZJH 方案文件
    clobber(strPath, "{ main broken");                            // 20261021 ZJH 主文件坏
    clobber(quartz::foundation::backupPathOf(strPath), "{ bak broken");   // 20261021 ZJH 备份也坏
    Solution out;                                                 // 20261021 ZJH 读出来的
    QString strErr;                                               // 20261021 ZJH 原因
    QStringList lstRecovered;                                     // 20261021 ZJH 退备份的说明
    CHECK_FALSE(loadSolutionFile(strPath, flowDirOf(dir.path()), hc13Registry(), &out, &strErr, nullptr, &lstRecovered));
    CHECK(lstRecovered.isEmpty());
    CHECK_FALSE(strErr.isEmpty());
    SUBCASE("no backup at all") {
        QFile::remove(quartz::foundation::backupPathOf(strPath));  // 20261021 ZJH 新装的现场：没有备份
        CHECK_FALSE(loadSolutionFile(strPath, flowDirOf(dir.path()), hc13Registry(), &out, &strErr, nullptr, &lstRecovered));
        CHECK(lstRecovered.isEmpty());
    }
}

TEST_CASE("HC13-recipe-flow-falls-back: a corrupt shared flow file or recipe file loads from its own backup") {
    QTemporaryDir dir;                                            // 20261021 ZJH 临时目录
    REQUIRE(dir.isValid());
    const QString strFlowDir = flowDirOf(dir.path());             // 20261021 ZJH 流程目录
    REQUIRE(QDir().mkpath(strFlowDir));
    const QString strFlowPath = strFlowDir + QLatin1Char('/') + RecipeDoc::flowFileName(QStringLiteral("AA区圆角"));   // 20261021 ZJH 流程文件
    const QString strRecipePath = dir.path() + QStringLiteral("/小件.recipe.json");   // 20261021 ZJH 配方文件
    QString strErr;
    Solution flow = makeFlow(QStringLiteral("AA区圆角"));
    REQUIRE(flow.save(strFlowPath, &strErr));
    REQUIRE(flow.save(strFlowPath, &strErr));                     // 20261021 ZJH 流程有 bak
    RecipeDoc recipe = makeRecipe(QString(), QStringLiteral("AA区圆角"), 0.66);   // 20261021 ZJH 不写名字：按文件名兜底
    REQUIRE(recipe.save(strRecipePath, &strErr));
    recipe.mapParams[RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("轮廓匹配"))].set(QStringLiteral("minScore"), 0.77);   // 20261021 ZJH 第二版参数
    REQUIRE(recipe.save(strRecipePath, &strErr));                 // 20261021 ZJH 配方 bak = 0.66 那一版
    SUBCASE("flow file truncated") {
        truncateHalf(strFlowPath);                                // 20261021 ZJH 共用流程断电截断
        Solution out;
        QStringList lstRecovered;
        REQUIRE_MESSAGE(loadSolutionFile(strRecipePath, strFlowDir, hc13Registry(), &out, &strErr, nullptr, &lstRecovered), strErr.toStdString());
        CHECK(minScoreOf(out) == doctest::Approx(0.77));          // 20261021 ZJH 配方是主文件那一版
        REQUIRE(lstRecovered.size() == 1);
        CHECK(lstRecovered.first().contains(QStringLiteral("流程")));   // 20261021 ZJH 说的是流程文件
        CHECK(out.isDirty());
        Solution plain;                                           // 20261021 ZJH 不许退备份时照原样报「流程读不了」
        CHECK_FALSE(loadSolutionFile(strRecipePath, strFlowDir, hc13Registry(), &plain, &strErr));
    }
    SUBCASE("recipe file truncated") {
        truncateHalf(strRecipePath);                              // 20261021 ZJH 配方断电截断
        Solution out;
        QStringList lstRecovered;
        REQUIRE_MESSAGE(loadSolutionFile(strRecipePath, strFlowDir, hc13Registry(), &out, &strErr, nullptr, &lstRecovered), strErr.toStdString());
        CHECK(minScoreOf(out) == doctest::Approx(0.66));          // 20261021 ZJH 用的是配方的备份
        REQUIRE(lstRecovered.size() == 1);
        CHECK(lstRecovered.first().contains(QStringLiteral("小件.recipe.json")));   // 20261021 ZJH 点名配方文件
        CHECK(out.isDirty());
    }
}
