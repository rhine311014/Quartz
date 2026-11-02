// 20261102 ZJH 第 3 刀（U2 删 BV）：老方案里的 BV 对位配置段（顶层 "align"）打开时拿掉（LegacyAlign.h）。
// 钉住五件事：段里点名的拍照位置工位怎么读（顺序、去空白、去重、坏形状跳过）；整份方案拿掉段、置脏、告警只一句并点名还在的位置工位、工位本身不动；
// 没有段的方案一字不动、再来一遍什么都不做；比对读（不要告警）照拿但不记审计；装载老文件（整份方案的主文件与备份、配方 + 流程）时真的走到这里、存回去段就没了。
// 过滤用 ASCII 文件名：build/Debug/quartz_tests.exe -sf="*TestLegacyAlign*"
#include <doctest/doctest.h>

#include "LegacyAlign.h"    // 被测
#include "Logger.h"         // 审计收进内存
#include "RecipeDoc.h"      // loadSolutionFile / saveSolutionFile
#include "Solution.h"
#include "ToolRegistry.h"   // 空注册表：图像源节点的读写与合成都用不到算子规格

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QTemporaryDir>
#include <QUuid>
#include <QVector>
#include <algorithm>
#include <memory>

using namespace quartz::vision;

namespace {

// 20261102 ZJH 一段对位配置：BV 工位 WS0 两个位置（WS0-位置1、两头带空白的 WS0-位置2），WS1 一个位置用着早删了的工位、一个位置又用 WS0-位置1
QJsonObject alignSection() {
    const QJsonObject p1{{QStringLiteral("index"), 0}, {QStringLiteral("station"), QStringLiteral("WS0-位置1")}};
    const QJsonObject p2{{QStringLiteral("index"), 1}, {QStringLiteral("station"), QStringLiteral(" WS0-位置2 ")}};
    const QJsonObject pGone{{QStringLiteral("index"), 0}, {QStringLiteral("station"), QStringLiteral("早删了")}};
    const QJsonObject pDup{{QStringLiteral("index"), 1}, {QStringLiteral("station"), QStringLiteral("WS0-位置1")}};
    const QJsonObject ws0{{QStringLiteral("name"), QStringLiteral("WS0")}, {QStringLiteral("positions"), QJsonArray{p1, p2}}};
    const QJsonObject ws1{{QStringLiteral("name"), QStringLiteral("WS1")}, {QStringLiteral("positions"), QJsonArray{pGone, pDup}}};
    return QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("system"), QJsonObject{{QStringLiteral("commXYUnitExp"), 3}}},
                       {QStringLiteral("workstations"), QJsonArray{ws0, ws1}}};
}

// 20261102 ZJH 老方案：检测工位「工位1」+ 两个拍照位置工位；顶层带 align 段（Solution 不认它了：放在 extra，同老文件读进来的样子）与一个别的未知键
Solution oldSolution() {
    Solution s = Solution::makeEmpty(QStringLiteral("老方案"));
    s.stations << Solution::makeInspectionStation(QStringLiteral("工位1"), {QStringLiteral("C1")})
               << Solution::makeInspectionStation(QStringLiteral("WS0-位置1"), {QStringLiteral("C2")})
               << Solution::makeInspectionStation(QStringLiteral("WS0-位置2"), {QStringLiteral("C3")});
    s.extra.insert(QStringLiteral("align"), alignSection());
    s.extra.insert(QStringLiteral("future"), 1);   // 20261102 ZJH 别的未知键：原样留
    s.clearDirty();   // 20261102 ZJH 从干净开始（用例看拿掉之后有没有置脏）
    return s;
}

// 20261102 ZJH 方案整份的 JSON 文本（逐字节比对用）
QByteArray dump(const Solution& s) { return QJsonDocument(s.toJson()).toJson(QJsonDocument::Compact); }

// 20261102 ZJH 工位名列表（看工位动没动）
QStringList stationNames(const Solution& s) {
    QStringList lst;
    for (const StationDef& d : s.stations) lst << d.strName;
    return lst;
}

// 20261102 ZJH 盘上这份文件的顶层有没有 align 键
bool fileHasAlign(const QString& strPath) {
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    REQUIRE(doc.isObject());
    return doc.object().contains(QStringLiteral("align"));
}

// 20261102 ZJH 告警里提到某个字样的条数
int countMentions(const QStringList& lst, const QString& str) {
    return static_cast<int>(std::count_if(lst.cbegin(), lst.cend(), [&str](const QString& s) { return s.contains(str); }));
}

// 20261102 ZJH 告警里说 align 段的那一句（要求恰好一句；装载时别的告警不掺进来比）
QString alignWarning(const QStringList& lst) {
    REQUIRE(countMentions(lst, QStringLiteral("align")) == 1);
    return *std::find_if(lst.cbegin(), lst.cend(), [](const QString& s) { return s.contains(QStringLiteral("align")); });
}

// 20261102 ZJH 把日志接到内存里收审计行（同 TestLegacyLocate 的 LegacyAuditCapture；结束时复位日志单例并删目录）
struct AlignAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {   // 20261102 ZJH 写线程送来的行收进列表
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }   // 20261102 ZJH 拷一份
        mutable QMutex mutex;   // 20261102 ZJH 护 lines
        QStringList lines;      // 20261102 ZJH 收到的行
    };
    AlignAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_legacy_align_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);                                        // 20261102 ZJH 日志目录
        quartz::foundation::Logger::instance().resetForTests();       // 20261102 ZJH 从干净的单例起
        pMem = std::make_shared<MemorySink>();                        // 20261102 ZJH 收集器
        quartz::foundation::Logger::instance().addSink(pMem);         // 20261102 ZJH 接上
        quartz::foundation::LoggerConfig c;                           // 20261102 ZJH 配置
        c.strDir = strDir;                                            // 20261102 ZJH 写临时目录（不碰真 audit.log）
        REQUIRE(quartz::foundation::Logger::instance().start(c));     // 20261102 ZJH 启动
    }
    ~AlignAuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();       // 20261102 ZJH 复位
        QDir(strDir).removeRecursively();                             // 20261102 ZJH 删目录
    }
    // 20261102 ZJH 收到的审计行里含 strKey 的条数
    int auditCount(const QString& strKey) {
        REQUIRE(quartz::foundation::Logger::instance().flush());      // 20261102 ZJH 等写线程排空
        int n = 0;                                                    // 20261102 ZJH 条数
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit")) && s.contains(strKey)) ++n;   // 20261102 ZJH 审计行且含关键字
        }
        return n;                                                     // 20261102 ZJH 交回
    }
    QString strDir;                       // 20261102 ZJH 日志目录
    std::shared_ptr<MemorySink> pMem;     // 20261102 ZJH 收集器
};

}   // namespace

TEST_CASE("K3 legacy align: the position stations named by the section are read in order, trimmed and de-duplicated; malformed parts are skipped") {
    CHECK(legacyAlignPositionStations(alignSection()) == (QStringList{QStringLiteral("WS0-位置1"), QStringLiteral("WS0-位置2"), QStringLiteral("早删了")}));
    CHECK(legacyAlignPositionStations(QJsonObject()).isEmpty());   // 20261102 ZJH 空段
    CHECK(legacyAlignPositionStations(QJsonObject{{QStringLiteral("workstations"), QJsonObject()}}).isEmpty());   // 20261102 ZJH workstations 不是数组
    // 20261102 ZJH BV 工位不是对象、没有 positions；位置不是对象、工位名空白 / 不是文本：都跳过，只收「P」
    const QJsonArray arrPos{QJsonObject{{QStringLiteral("station"), QStringLiteral("  ")}}, QJsonObject{{QStringLiteral("station"), 3}},
                            QStringLiteral("x"), QJsonObject{{QStringLiteral("station"), QStringLiteral("P")}}};
    const QJsonObject bad{{QStringLiteral("workstations"), QJsonArray{5, QJsonObject{{QStringLiteral("name"), QStringLiteral("WS")}},
                                                                      QJsonObject{{QStringLiteral("positions"), arrPos}}}}};
    CHECK(legacyAlignPositionStations(bad) == QStringList{QStringLiteral("P")});
}

TEST_CASE("K3 legacy align: upgrading drops the section, marks the solution dirty and warns once naming the position stations still in it; a second pass does nothing") {
    Solution sol = oldSolution();
    const QStringList lstStations = stationNames(sol);   // 20261102 ZJH 工位不动
    QStringList lstWarn{QStringLiteral("前面别人的告警")};   // 20261102 ZJH 只追加，不清别人的
    CHECK(upgradeLegacyAlignSection(&sol, &lstWarn));
    CHECK(sol.isDirty());   // 20261102 ZJH 存盘把段去掉
    CHECK_FALSE(sol.extra.contains(QStringLiteral("align")));
    CHECK_FALSE(sol.toJson().contains(QStringLiteral("align")));   // 20261102 ZJH 写出去也没有了
    CHECK(sol.extra.value(QStringLiteral("future")).toInt() == 1);   // 20261102 ZJH 别的未知键原样
    CHECK(stationNames(sol) == lstStations);   // 20261102 ZJH 位置工位不删（可能另有用处），只点名
    // 20261102 ZJH 告警只多一句：点名还在的两个位置工位（各一次），早删了的、普通工位不提
    REQUIRE(lstWarn.size() == 2);
    CHECK(lstWarn[0] == QStringLiteral("前面别人的告警"));
    const std::string strWarn1 = lstWarn[1].toStdString();   // 20261102 ZJH 先拷出来：INFO 是惰性的，后面清了 lstWarn 再有断言失败时会越界取下标（Debug 断言弹框挂住整个进程）
    INFO(strWarn1);
    CHECK(lstWarn[1].contains(QStringLiteral("align")));
    CHECK(lstWarn[1].count(QStringLiteral("WS0-位置1")) == 1);
    CHECK(lstWarn[1].count(QStringLiteral("WS0-位置2")) == 1);
    CHECK_FALSE(lstWarn[1].contains(QStringLiteral("早删了")));
    CHECK_FALSE(lstWarn[1].contains(QStringLiteral("工位1")));
    // 20261102 ZJH 再来一遍：没有段了，不置脏、不告警
    sol.clearDirty();
    lstWarn.clear();
    CHECK_FALSE(upgradeLegacyAlignSection(&sol, &lstWarn));
    CHECK_FALSE(sol.isDirty());
    CHECK(lstWarn.isEmpty());
    CHECK_FALSE(upgradeLegacyAlignSection(nullptr, &lstWarn));   // 20261102 ZJH 空方案
    CHECK(lstWarn.isEmpty());
}

TEST_CASE("K3 legacy align: a solution without the section is left byte for byte; an empty or malformed section is still dropped with the plain warning") {
    Solution sol = oldSolution();
    sol.extra.remove(QStringLiteral("align"));   // 20261102 ZJH 新方案：没有这个段
    sol.clearDirty();
    const QByteArray before = dump(sol);
    QStringList lstWarn;
    CHECK_FALSE(upgradeLegacyAlignSection(&sol, &lstWarn));
    CHECK(dump(sol) == before);
    CHECK_FALSE(sol.isDirty());
    CHECK(lstWarn.isEmpty());
    // 20261102 ZJH 段的值不是对象、是空对象、点名的工位都已不在：照样拿掉，告警一句、不点工位
    const QJsonObject onlyGone{{QStringLiteral("workstations"),
                                QJsonArray{QJsonObject{{QStringLiteral("positions"), QJsonArray{QJsonObject{{QStringLiteral("station"), QStringLiteral("早删了")}}}}}}}};
    const QVector<QJsonValue> vecOdd{QJsonValue(5), QJsonValue(QJsonObject()), QJsonValue(onlyGone)};
    for (qsizetype i = 0; i < vecOdd.size(); ++i) {
        INFO(i);
        Solution odd = oldSolution();
        odd.extra.insert(QStringLiteral("align"), vecOdd.at(i));
        odd.clearDirty();
        QStringList lstOdd;
        CHECK(upgradeLegacyAlignSection(&odd, &lstOdd));
        CHECK(odd.isDirty());
        CHECK_FALSE(odd.extra.contains(QStringLiteral("align")));
        REQUIRE(lstOdd.size() == 1);
        CHECK(lstOdd[0].contains(QStringLiteral("align")));
        CHECK_FALSE(lstOdd[0].contains(QStringLiteral("WS0-位置1")));
        CHECK_FALSE(lstOdd[0].contains(QStringLiteral("早删了")));
    }
}

// 20261102 ZJH 比对读盘（调用方不要告警：运行画面核盘上内容、模板页取版本）照样拿、置脏，但不记审计——
// 否则存盘之前每比对一次就多一条「BV 对位配置删除」；真装载（要告警）记一条
TEST_CASE("K3 legacy align: a comparison read (no warning list) drops the section and marks dirty without an audit line; a real load audits once") {
    AlignAuditCapture cap;
    const QString strKey = QStringLiteral("BV 对位配置删除");
    Solution solCompare = oldSolution();   // 20261102 ZJH 比对读的那份
    CHECK(upgradeLegacyAlignSection(&solCompare, nullptr));
    CHECK_FALSE(solCompare.extra.contains(QStringLiteral("align")));
    CHECK(solCompare.isDirty());
    CHECK(cap.auditCount(strKey) == 0);   // 20261102 ZJH 比对读不记
    Solution sol = oldSolution();
    QStringList lstWarn;
    CHECK(upgradeLegacyAlignSection(&sol, &lstWarn));
    CHECK(cap.auditCount(strKey) == 1);   // 20261102 ZJH 真装载记一条
    CHECK(lstWarn.size() == 1);
}

TEST_CASE("K3 legacy align: loading a saved plain solution drops its align section and says so once, from the main file and from the backup; saved back the section is gone") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    ToolRegistry registry;   // 20261102 ZJH 空注册表
    const QString strFlowDir = dir.path() + QStringLiteral("/flows");
    Solution sol = oldSolution();
    QString strErr;
    // 20261102 ZJH ① 主文件：老文件顶层真有 align（Solution 把未知键原样写回去）
    const QString strPath = dir.path() + QStringLiteral("/old.json");
    REQUIRE_MESSAGE(sol.save(strPath, &strErr), strErr.toStdString());
    REQUIRE(fileHasAlign(strPath));
    Solution out;
    QStringList lstWarn;
    REQUIRE_MESSAGE(loadSolutionFile(strPath, strFlowDir, registry, &out, &strErr, &lstWarn), strErr.toStdString());
    CHECK_FALSE(out.extra.contains(QStringLiteral("align")));
    CHECK(out.extra.value(QStringLiteral("future")).toInt() == 1);
    CHECK(out.isDirty());   // 20261102 ZJH 下次存盘把段去掉
    CHECK(out.station(QStringLiteral("WS0-位置1")) != nullptr);   // 20261102 ZJH 位置工位还在
    INFO(lstWarn.join(QLatin1Char('\n')).toStdString());
    const QString strWarn = alignWarning(lstWarn);   // 20261102 ZJH 只告警一句
    CHECK(strWarn.contains(QStringLiteral("WS0-位置1")));
    CHECK(strWarn.contains(QStringLiteral("WS0-位置2")));
    // 20261102 ZJH 存回去：盘上没有 align 了；再读不再告警
    REQUIRE_MESSAGE(out.save(strPath, &strErr), strErr.toStdString());
    CHECK_FALSE(fileHasAlign(strPath));
    Solution again;
    QStringList lstWarnAgain;
    REQUIRE_MESSAGE(loadSolutionFile(strPath, strFlowDir, registry, &again, &strErr, &lstWarnAgain), strErr.toStdString());
    CHECK(countMentions(lstWarnAgain, QStringLiteral("align")) == 0);
    CHECK(again.extra.value(QStringLiteral("future")).toInt() == 1);

    // 20261102 ZJH ② 主文件坏了退备份：备份里还有 align，照样拿、照样告警
    const QString strPath2 = dir.path() + QStringLiteral("/old2.json");
    REQUIRE_MESSAGE(sol.save(strPath2, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(sol.save(strPath2, &strErr), strErr.toStdString());   // 20261102 ZJH 第二次存：上一版留成 .bak
    {
        QFile f(strPath2);   // 20261102 ZJH 把主文件写坏
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("{ not json");
    }
    Solution fromBak;
    QStringList lstWarnBak;
    QStringList lstRecovered;   // 20261102 ZJH 给了 = 允许退备份
    REQUIRE_MESSAGE(loadSolutionFile(strPath2, strFlowDir, registry, &fromBak, &strErr, &lstWarnBak, &lstRecovered), strErr.toStdString());
    CHECK_FALSE(lstRecovered.isEmpty());   // 20261102 ZJH 确实走的备份
    CHECK_FALSE(fromBak.extra.contains(QStringLiteral("align")));
    INFO(lstWarnBak.join(QLatin1Char('\n')).toStdString());
    CHECK(alignWarning(lstWarnBak).contains(QStringLiteral("WS0-位置1")));
}

// 20261102 ZJH 配方分层：align 段在流程文件里（老程序写流程时整段带出去）——合成出来的方案照样拿掉，存盘后流程文件里也没有了
TEST_CASE("K3 legacy align: a recipe whose flow file still carries the section loads without it and saving rewrites the flow file without it") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    ToolRegistry registry;   // 20261102 ZJH 空注册表（配方给全了每个节点的参数，合成用不到规格缺省）
    const QString strFlowDir = dir.path() + QStringLiteral("/flows");
    const QString strRecipe = dir.path() + QStringLiteral("/产品A.recipe.json");
    Solution sol = oldSolution();
    QString strErr;
    REQUIRE_MESSAGE(saveSolutionFile(sol, strRecipe, strFlowDir, &strErr), strErr.toStdString());   // 20261102 ZJH 写出流程 + 配方
    const QString strFlowPath = strFlowDir + QLatin1Char('/') + RecipeDoc::flowFileName(QStringLiteral("老方案"));
    REQUIRE(fileHasAlign(strFlowPath));   // 20261102 ZJH 流程文件里带着段（老程序的样子）
    Solution out;
    QStringList lstWarn;
    REQUIRE_MESSAGE(loadSolutionFile(strRecipe, strFlowDir, registry, &out, &strErr, &lstWarn), strErr.toStdString());
    REQUIRE(isRecipeLayered(out));   // 20261102 ZJH 确实是合成出来的
    CHECK_FALSE(out.extra.contains(QStringLiteral("align")));
    CHECK(out.isDirty());
    INFO(lstWarn.join(QLatin1Char('\n')).toStdString());
    CHECK(alignWarning(lstWarn).contains(QStringLiteral("WS0-位置1")));
    REQUIRE_MESSAGE(saveSolutionFile(out, strRecipe, strFlowDir, &strErr), strErr.toStdString());
    CHECK_FALSE(fileHasAlign(strFlowPath));   // 20261102 ZJH 流程文件重写后没有了
}
