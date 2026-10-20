// 20261020 ZJH Q15f-P3 存结果插件的端到端用例（设计 docs/superpowers/specs/2026-10-20-quartz-q15f-save-results-design.md R2–R5、R7，取舍 F-c…F-p）：
// 真宿主 + 假产线 + plugins/comm 的真 DLL，目录用临时目录：开跑出结果建文件（BOM + 表头 + 行，可选列与计时）、停机关文件、再跑另开、同一秒撞名加后缀、
// 结果区清单改了另开带 -2 的、换配方另开、按日格式停了再起接着写 / 表头变了换后缀、按配方号格式准备期里接着写 / 新的准备期清空、
// 两个实例同一文件挡写另开、开不了时计数恢复时报、停实例时排着的结果写完、中文目录、只声明监视
#include <doctest/doctest.h>
#include "CommPluginHost.h"    // 宿主
#include "RecipeManager.h"     // 20261020 ZJH Q15f 评审：真的准备 / 卸载配方（方案库夹具）
#include "SaveResultsCsv.h"    // 20261020 ZJH 算「此刻」的时间格式文件名（同一秒撞名的用例）
#include "Solution.h"          // 20261020 ZJH 空方案（换型的假装载器）

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <functional>
#include <memory>

using namespace quartz::app;   // 20261020 ZJH 宿主在应用层
using quartz::vision::LineCaller;
using quartz::vision::LineCommand;
using quartz::vision::LineResult;
using quartz::vision::LineRuntime;
using quartz::vision::LineSource;
using quartz::vision::LineSteps;

namespace {   // 20261020 ZJH 本文件私有

bool pumpUntil(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (!fn()) {
        if (t.elapsed() > nMaxMs) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return true;
}

// 20261020 ZJH 假产线（起停都成）
struct SrLine {
    bool bStarted = false;
    LineSteps steps() {
        LineSteps s;
        s.fnAssemble = [this](QString*) { bStarted = false; return true; };
        s.fnStart = [this](bool, QString*) { bStarted = true; return true; };
        s.fnStop = [this] { bStarted = false; };
        s.fnRelease = [this] { bStarted = false; };
        s.fnStarted = [this] { return bStarted; };
        s.fnHasStations = [] { return true; };
        s.fnBusyAction = [] { return QString(); };
        s.fnQuiesce = [] {};
        s.fnJobStations = [] { return QStringList{QStringLiteral("甲")}; };
        s.fnSingleStart = [this](const QStringList&, QString*) { bStarted = true; return true; };
        s.fnSingleStop = [this] { bStarted = false; };
        s.fnSetIterParams = [](const QVector<quartz::vision::LineIterParam>&, QString*) { return true; };
        return s;
    }
};

// 20261020 ZJH 宿主 + 运行时 + 汇集器 + 临时目录（strSub 非空时结果写进临时目录下的这个子目录）；
// bRecipes：再挂一个方案库（a = 1 号、b = 2 号，空方案），能真的准备 / 卸载配方（同 TestLineRuntime 的 RecipeRig）
struct SrRig {
    QTemporaryDir                 tmp;
    QString                       strDir;   // 20261020 ZJH 结果目录
    QTemporaryDir                 dirRecipes;   // 20261020 ZJH 方案库目录
    quartz::vision::Solution      sol = quartz::vision::Solution::makeEmpty(QStringLiteral("a"));   // 20261020 ZJH 换型的方案
    quartz::vision::LineResultHub hub;
    SrLine                        line;
    LineRuntime                   rt;
    std::unique_ptr<quartz::vision::RecipeManager> pMgr;   // 20261020 ZJH 换型管理器（比运行时后建先死）
    std::unique_ptr<CommPluginHost> pHost;
    explicit SrRig(const QString& strSub = QString(), bool bRecipes = false) {
        REQUIRE(tmp.isValid());
        strDir = strSub.isEmpty() ? tmp.path() : tmp.filePath(strSub);
        rt.setSteps(line.steps());
        rt.setResultHub(&hub);
        if (bRecipes) {   // 20261020 ZJH 方案库：两份配方文件 + 按文件名造空方案的假装载器
            REQUIRE(dirRecipes.isValid());
            for (const QString& strName : {QStringLiteral("a"), QStringLiteral("b")}) {
                QFile f(dirRecipes.filePath(strName + QStringLiteral(".json")));
                REQUIRE(f.open(QIODevice::WriteOnly));
                f.write(QStringLiteral("{\"name\":\"%1\",\"stations\":[]}").arg(strName).toUtf8());
            }
            pMgr = std::make_unique<quartz::vision::RecipeManager>(sol, dirRecipes.filePath(QStringLiteral("a.json")));
            pMgr->setLoader([](const QString& strPath, quartz::vision::Solution* pOut, QString*) {
                *pOut = quartz::vision::Solution::makeEmpty(QFileInfo(strPath).completeBaseName());
                return true;
            });
            rt.attachRecipeManager(pMgr.get());
            pMgr->rescan(dirRecipes.path());
        }
        pHost = std::make_unique<CommPluginHost>(&rt, &hub);
        pHost->loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/comm"));
        pHost->setRecipeSource([] { return QVector<CommRecipeEntry>{}; });
        pHost->refreshRecipes();
        REQUIRE(rt.boot(false, nullptr));
    }
    // 20261020 ZJH 准备一个配方（PLC 口径：带号）；返回成没成
    bool prepare(int nNo) {
        bool bDone = false, bOk = false;   // 20261020 ZJH 回调来了没有、成没成
        rt.submit(LineCommand::PrepareRecipe, LineCaller{LineSource::Plc, QString()}, quartz::vision::LineArgs{true, nNo}, [&](const LineResult& r) {
            bOk = r.bOk;
            bDone = true;
        });
        REQUIRE(pumpUntil([&bDone] { return bDone; }, 5000));
        return bOk;
    }
    ~SrRig() { pHost.reset(); }   // 20261020 ZJH 先停实例（关文件）再删临时目录
    void add(int nId, const QJsonObject& objMore, const QString& strDirOverride = QString()) {
        CommInstanceConfig c;
        c.nId = nId;
        c.strPlugin = QStringLiteral("saveresults");
        c.strName = QStringLiteral("save-%1").arg(nId);
        c.nAccess = kCommAccessMonitor;
        c.objParams = QJsonObject{{QStringLiteral("directory"), QDir::toNativeSeparators(strDirOverride.isEmpty() ? strDir : strDirOverride)}};
        for (auto it = objMore.begin(); it != objMore.end(); ++it) c.objParams.insert(it.key(), it.value());
        QString strErr;
        REQUIRE_MESSAGE(pHost->addInstance(c, &strErr) == nId, strErr.toStdString());
        REQUIRE_MESSAGE(pHost->startInstance(nId, &strErr), strErr.toStdString());
    }
    void run(LineCommand eCmd) {
        bool bDone = false;
        rt.submit(eCmd, LineCaller{LineSource::Ui, QStringLiteral("tester")}, quartz::vision::LineArgs{}, [&](const LineResult&) { bDone = true; });
        REQUIRE(pumpUntil([&bDone] { return bDone; }, 5000));
    }
    // 20261020 ZJH 喂一条记录：帧到 → 跑完 12 ms、流程 9 ms（采集 3 ms）；nWidth ≥ 0 时带一个开放值（要先 setLayout）
    void feed(bool bOk, int nWidth = -1) {
        quartz::vision::RunRecord r;
        r.strStation = QStringLiteral("甲");
        r.bHasFrame = true;
        r.bOk = bOk;
        r.nFrameTsUs = 1000000;
        r.nDoneTsUs = 1012000;
        r.report.nTotalUs = 9000;
        if (nWidth >= 0) {
            quartz::vision::ExposedValue ev;
            ev.strNode = QStringLiteral("测");
            ev.strRef = QStringLiteral("width");
            ev.value = nWidth;
            ev.nFlags = quartz::vision::exposeflag::kValid | quartz::vision::exposeflag::kComputed;
            r.vecExposed = {ev};
        }
        hub.onRecord(r);
    }
    // 20261020 ZJH 目录里的 csv 文件名（排好序）
    QStringList files() const { return QDir(strDir).entryList(QStringList{QStringLiteral("*.csv")}, QDir::Files, QDir::Name); }
    // 20261020 ZJH 一个文件的全部行（去掉 BOM；文件里有 BOM 时 *pBom = 真）
    QStringList lines(const QString& strFile, bool* pBom = nullptr) const {
        QFile f(QDir(strDir).filePath(strFile));
        if (!f.open(QIODevice::ReadOnly)) return {};
        QByteArray ba = f.readAll();
        if (pBom) *pBom = ba.startsWith("\xEF\xBB\xBF");
        if (ba.startsWith("\xEF\xBB\xBF")) ba.remove(0, 3);
        QStringList lst = QString::fromUtf8(ba).split(QStringLiteral("\r\n"));
        if (!lst.isEmpty() && lst.last().isEmpty()) lst.removeLast();
        return lst;
    }
    // 20261020 ZJH 所有 csv 的数据行总数（不算表头）
    int dataRows() const {
        int n = 0;
        for (const QString& f : files()) n += std::max(0, static_cast<int>(lines(f).size()) - 1);
        return n;
    }
    QString log(int nId) const { return pHost->instanceLog(nId).join(QLatin1Char('\n')); }
};

quartz::vision::ExposeItem widthItem() {
    quartz::vision::ExposeItem it;   // 20261020 ZJH 结果区一项：甲.测.width → 宽度（DINT 0）
    it.eKind = quartz::vision::ExposeKind::Result;
    it.strStation = QStringLiteral("甲");
    it.strNode = QStringLiteral("测");
    it.strRef = QStringLiteral("width");
    it.strName = QStringLiteral("宽度");
    it.eType = quartz::vision::ExposeType::DInt;
    it.nSlot = 0;
    return it;
}

quartz::vision::ExposeItem heightItem() {
    quartz::vision::ExposeItem it = widthItem();   // 20261020 ZJH 第二项：甲.测.height → 高度（DINT 1）
    it.strRef = QStringLiteral("height");
    it.strName = QStringLiteral("高度");
    it.nSlot = 1;
    return it;
}

// 20261020 ZJH 本地日期 yyyyMMdd（同插件的按日文件名）
QString today() { return QDate::currentDate().toString(QStringLiteral("yyyyMMdd")); }

}   // namespace

TEST_CASE("Q15f-P3 save results plugin: a run writes BOM, header and quoted rows with timing; halting closes the file and the next run opens another; a layout change opens a -2 file; a recipe change opens its own file") {
    SrRig rig;
    rig.hub.setLayout({widthItem()});
    rig.add(1, QJsonObject{{QStringLiteral("addMeasId"), true}, {QStringLiteral("addTiming"), true}});
    INFO(rig.log(1).toStdString());
    // 20261020 ZJH 评审 B-M10：插件只声明监视
    for (const CommPluginRecord& r : rig.pHost->plugins()) {
        if (r.strName == QStringLiteral("saveresults")) CHECK(r.nCapabilities == kCommAccessMonitor);
    }
    rig.run(LineCommand::StartContinuous);
    rig.feed(true, 42);
    rig.feed(false, 43);
    REQUIRE(pumpUntil([&] { return rig.files().size() == 1 && rig.lines(rig.files().at(0)).size() == 3; }, 5000));
    const QString strFirst = rig.files().at(0);   // 20261020 ZJH 第一个文件
    CHECK(strFirst.endsWith(QStringLiteral("Z-0.csv")));   // 20261020 ZJH UTC 时间 + 0 号配方（没接方案库）
    bool bBom = false;
    const QStringList lst = rig.lines(strFirst, &bBom);
    CHECK(bBom);
    CHECK(lst.at(0) == QStringLiteral(R"("Result ID","Recipe ID","Job ID","Status","Measurement ID","Timestamp","Execution start","Execution end","Acquisition duration [ms]","Processing duration [ms]","宽度")"));
    CHECK(lst.at(1).startsWith(QStringLiteral(R"("1","0",)")));
    CHECK(lst.at(1).endsWith(QStringLiteral(R"(,"3","9","42")")));   // 20261020 ZJH 评审 B-M10：宿主算的计时（采集 3 ms、处理 9 ms）进了 CSV
    CHECK(lst.at(2).endsWith(QStringLiteral(R"(,"43")")));
    CHECK(lst.at(1).count(QLatin1Char(',')) == lst.at(0).count(QLatin1Char(',')));   // 20261020 ZJH 列数对得上
    // 20261020 ZJH 停机：关文件；再跑：另开一个
    rig.run(LineCommand::Halt);
    REQUIRE(pumpUntil([&] { return rig.log(1).contains(QStringLiteral("关文件（产线停了）")); }, 3000));
    rig.run(LineCommand::Reset);
    rig.run(LineCommand::StartContinuous);
    rig.feed(true, 44);
    REQUIRE(pumpUntil([&] { return rig.files().size() == 2; }, 5000));
    CHECK(rig.lines(strFirst).size() == 3);   // 20261020 ZJH 上一个没被动
    // 20261020 ZJH 结果区清单改了（多一项）：另开一个带后缀的，表头是新的
    rig.hub.setLayout({widthItem(), heightItem()});
    rig.feed(true, 45);
    REQUIRE(pumpUntil([&] { return rig.files().size() == 3; }, 5000));
    QString strNew;   // 20261020 ZJH 新表头的文件
    for (const QString& f : rig.files()) {
        if (rig.lines(f).value(0).endsWith(QStringLiteral(R"("宽度","高度")"))) strNew = f;
    }
    REQUIRE_FALSE(strNew.isEmpty());
    CHECK(strNew.contains(QStringLiteral("-0-")));   // 20261020 ZJH 配方号之后带后缀
    // 20261020 ZJH 评审 A-I4 / B-I4：结果的配方号变了（作业换了配方）——关旧的、开这个配方自己的文件
    rig.hub.beginContinuous(99, 2, {QStringLiteral("甲")});
    rig.feed(true, 46);
    REQUIRE(pumpUntil([&] { return rig.log(1).contains(QStringLiteral("关文件（配方变了）")); }, 3000));
    QString strRecipe2;   // 20261020 ZJH 2 号配方的文件
    REQUIRE(pumpUntil([&] {
        for (const QString& f : rig.files()) {
            if (f.endsWith(QStringLiteral("Z-2.csv"))) strRecipe2 = f;
        }
        return !strRecipe2.isEmpty() && rig.lines(strRecipe2).size() == 2;
    }, 5000));
    CHECK(rig.lines(strRecipe2).at(1).startsWith(QStringLiteral(R"("5","2","99",)")));   // 20261020 ZJH 结果号 5、配方 2、作业 99
}

TEST_CASE("Q15f review save results plugin: opening again within the same second takes a suffix instead of clearing the earlier file") {
    SrRig rig;
    // 20261020 ZJH 评审 A-M12：先把「此刻起 20 秒里每一秒」的同名文件都占上——撞名是必然，不靠停机再跑恰好落在同一秒
    const qint64 nNow = QDateTime::currentMSecsSinceEpoch();   // 20261020 ZJH 此刻
    quartz::saveresults::Settings s;   // 20261020 ZJH 缺省：时间格式
    for (int i = 0; i < 20; ++i) {
        QFile f(QDir(rig.strDir).filePath(QString::fromStdString(quartz::saveresults::fileNameOf(s, 0, nNow + i * 1000LL, "", 0))));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("keep\r\n");
    }
    rig.add(1, QJsonObject());
    rig.run(LineCommand::StartContinuous);
    rig.feed(true);
    QString strSuffixed;   // 20261020 ZJH 加了后缀的那个
    REQUIRE(pumpUntil([&] {
        for (const QString& f : rig.files()) {
            if (f.endsWith(QStringLiteral("-0-2.csv"))) strSuffixed = f;
        }
        return !strSuffixed.isEmpty() && rig.lines(strSuffixed).size() == 2;
    }, 5000));
    for (const QString& f : rig.files()) {   // 20261020 ZJH 占位的一个没被清空
        if (f != strSuffixed) CHECK(rig.lines(f) == QStringList{QStringLiteral("keep")});
    }
}

TEST_CASE("Q15f-P3 save results plugin: the daily format appends after a restart and takes a suffix for a changed header; it writes into a Chinese directory") {
    SrRig rig(QStringLiteral("结果 目录"));   // 20261020 ZJH 评审 B-M10：中文带空格的目录（不存在：插件建）
    const QString strDay = today();   // 20261020 ZJH 评审 B-M11：开始时的日期（跨零点就不断言接着写）
    rig.add(1, QJsonObject{{QStringLiteral("fileName"), QStringLiteral("dateAndRecipe")}, {QStringLiteral("delimiter"), QStringLiteral("semicolon")}});
    rig.run(LineCommand::StartContinuous);
    rig.feed(true);
    REQUIRE(pumpUntil([&] { return rig.files().size() == 1 && rig.lines(rig.files().at(0)).size() == 2; }, 5000));
    const QString strDaily = rig.files().at(0);   // 20261020 ZJH 当天的文件
    CHECK(strDaily.endsWith(QStringLiteral("-0.csv")));
    CHECK(rig.lines(strDaily).at(0).startsWith(QStringLiteral(R"("Result ID";"Recipe ID")")));
    // 20261020 ZJH 停实例再起：同一天同表头 → 接着写（不重写表头）
    rig.pHost->stopInstance(1);
    QString strErr;
    REQUIRE(rig.pHost->startInstance(1, &strErr));
    rig.feed(true);
    if (today() != strDay) return;   // 20261020 ZJH 跨了零点：换了一天的文件是对的，下面的断言不成立
    REQUIRE(pumpUntil([&] { return rig.lines(strDaily).size() == 3; }, 5000));
    CHECK(rig.files().size() == 1);
    CHECK(rig.lines(strDaily).at(2).startsWith(QStringLiteral(R"("2";)")));
    // 20261020 ZJH 评审 A-I4：停实例、结果区清单改了、再起——表头对不上不接着写（不错列），换 -2 写新表头，原文件不动
    rig.pHost->stopInstance(1);
    rig.hub.setLayout({widthItem()});
    REQUIRE(rig.pHost->startInstance(1, &strErr));
    rig.feed(true, 7);
    if (today() != strDay) return;   // 20261020 ZJH 同上
    const QString strSecond = strDaily.left(strDaily.size() - 4) + QStringLiteral("-2.csv");   // 20261020 ZJH 带后缀的（按名字排序时它在前面：不按位置取）
    REQUIRE(pumpUntil([&] { return rig.files().size() == 2 && rig.lines(strSecond).size() == 2; }, 5000));
    CHECK(rig.lines(strDaily).size() == 3);
    CHECK(rig.lines(strSecond).value(0).endsWith(QStringLiteral(R"(;"宽度")")));
    CHECK(rig.lines(strSecond).value(1).endsWith(QStringLiteral(R"(;"7")")));
}

TEST_CASE("Q15f review save results plugin: the recipe format keeps writing within a prepare period and clears only when a new period starts") {
    SrRig rig;
    rig.add(1, QJsonObject{{QStringLiteral("fileName"), QStringLiteral("recipe")}});
    const QString strFile = QStringLiteral("Quartz_recipe-0.csv");   // 20261020 ZJH 0 号配方的文件
    rig.run(LineCommand::StartContinuous);
    rig.feed(true);
    rig.feed(true);
    REQUIRE(pumpUntil([&] { return rig.files() == QStringList{strFile} && rig.lines(strFile).size() == 3; }, 5000));
    // 20261020 ZJH 评审 A-S1 / B-S1：停机关了文件，复位再跑——同一个准备期，接着写，不清空已写的两行
    rig.run(LineCommand::Halt);
    REQUIRE(pumpUntil([&] { return rig.log(1).contains(QStringLiteral("关文件（产线停了）")); }, 3000));
    rig.run(LineCommand::Reset);
    rig.run(LineCommand::StartContinuous);
    rig.feed(true);
    REQUIRE(pumpUntil([&] { return rig.lines(strFile).size() == 4; }, 5000));
    CHECK(rig.lines(strFile).at(3).startsWith(QStringLiteral(R"("3",)")));
    CHECK(rig.log(1).contains(QStringLiteral("接着写")));
    // 20261020 ZJH 停实例再起 = 新的准备期：清空重写（同 MERLIC「同一个配方再开一次覆盖」）
    rig.pHost->stopInstance(1);
    QString strErr;
    REQUIRE(rig.pHost->startInstance(1, &strErr));
    rig.feed(true);
    REQUIRE(pumpUntil([&] { return rig.lines(strFile).size() == 2; }, 5000));   // 20261020 ZJH 只剩表头 + 新的一行
    CHECK(rig.lines(strFile).at(1).startsWith(QStringLiteral(R"("4",)")));
}

TEST_CASE("Q15f review save results plugin: appending to a daily file whose last line was cut off starts on a new line") {
    SrRig rig;
    const QString strDay = today();   // 20261020 ZJH 开始时的日期（跨零点就不断言）
    // 20261020 ZJH 评审 A-M8：先放一份今天的文件——表头对得上，最后一行写到一半（磁盘满 / 断电留下的）
    {
        QFile f(QDir(rig.strDir).filePath(strDay + QStringLiteral("-0.csv")));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("\xEF\xBB\xBF\"Result ID\",\"Recipe ID\",\"Job ID\",\"Status\",\"Timestamp\"\r\n\"half");
    }
    rig.add(1, QJsonObject{{QStringLiteral("fileName"), QStringLiteral("dateAndRecipe")}});
    rig.run(LineCommand::StartContinuous);
    rig.feed(true);
    if (today() != strDay) return;   // 20261020 ZJH 跨了零点：写进了明天的文件
    const QString strFile = strDay + QStringLiteral("-0.csv");   // 20261020 ZJH 今天的文件
    REQUIRE(pumpUntil([&] { return rig.lines(strFile).size() == 3; }, 5000));
    CHECK(rig.lines(strFile).at(1) == QStringLiteral("\"half"));   // 20261020 ZJH 半行自成一行
    CHECK(rig.lines(strFile).at(2).startsWith(QStringLiteral(R"("1",)")));   // 20261020 ZJH 新行不粘在后面
    CHECK(rig.log(1).contains(QStringLiteral("没写完")));
}

TEST_CASE("Q15f review save results plugin: preparing a recipe starts a new prepare period; each recipe writes its own file; unpreparing closes it") {
    SrRig rig(QString(), true);   // 20261020 ZJH 带方案库：开机准备着 1 号
    REQUIRE(rig.rt.preparedRecipeNo() == 1);
    rig.add(1, QJsonObject{{QStringLiteral("fileName"), QStringLiteral("recipe")}});
    const QString f1 = QStringLiteral("Quartz_recipe-1.csv"), f2 = QStringLiteral("Quartz_recipe-2.csv");   // 20261020 ZJH 两个配方的文件
    rig.run(LineCommand::StartContinuous);
    rig.feed(true);
    rig.feed(true);
    REQUIRE(pumpUntil([&] { return rig.lines(f1).size() == 3; }, 5000));
    // 20261020 ZJH 换到 2 号：2 号的结果进 2 号自己的文件（Recipe ID 列 = 2）
    rig.run(LineCommand::Stop);
    REQUIRE(rig.prepare(2));
    rig.run(LineCommand::StartContinuous);
    rig.feed(true);
    REQUIRE(pumpUntil([&] { return rig.lines(f2).size() == 2; }, 5000));
    CHECK(rig.lines(f2).at(1).startsWith(QStringLiteral(R"("3","2",)")));
    CHECK(rig.lines(f1).size() == 3);   // 20261020 ZJH 1 号的没动
    // 20261020 ZJH 评审 A-S1 / 变异 P09：再准备 1 号 = 新的准备期——1 号的文件清空重写（同 MERLIC 的覆盖）
    rig.run(LineCommand::Stop);
    REQUIRE(rig.prepare(1));
    rig.run(LineCommand::StartContinuous);
    rig.feed(true);
    REQUIRE(pumpUntil([&] { return rig.lines(f1).size() == 2; }, 5000));
    CHECK(rig.lines(f1).at(1).startsWith(QStringLiteral(R"("4","1",)")));
    // 20261020 ZJH 卸载配方：开着的文件关掉（交出去）
    rig.run(LineCommand::Stop);
    rig.run(LineCommand::UnprepareRecipe);
    REQUIRE(pumpUntil([&] { return rig.log(1).count(QStringLiteral("关文件")) >= 3; }, 3000));   // 20261020 ZJH 2 号、1 号（第一次）、1 号（这一次）各关过
}

TEST_CASE("Q15f review save results plugin: two instances on the same daily file do not interleave; the second one writes a suffixed file") {
    SrRig rig;
    const QJsonObject objDaily{{QStringLiteral("fileName"), QStringLiteral("dateAndRecipe")}};   // 20261020 ZJH 按日：两个实例同名
    rig.add(1, objDaily);
    rig.add(2, objDaily);
    rig.run(LineCommand::StartContinuous);
    for (int i = 0; i < 3; ++i) rig.feed(true);
    // 20261020 ZJH 评审 A-M12 / A-M9：先开的挡写（取舍 F-k），后开的遇到共享冲突改写 -2——两个文件各三行，没有写花
    REQUIRE(pumpUntil([&] { return rig.files().size() == 2 && rig.dataRows() == 6; }, 5000));
    for (const QString& f : rig.files()) CHECK(rig.lines(f).size() == 4);
    CHECK((rig.log(1).contains(QStringLiteral("占着")) || rig.log(2).contains(QStringLiteral("占着"))));
}

TEST_CASE("Q15f review save results plugin: results that cannot be written are counted and reported once, and writing resumes when the directory works again") {
    SrRig rig;
    const QString strBlocked = QDir(rig.strDir).filePath(QStringLiteral("blocked"));   // 20261020 ZJH 目录位置上放一个同名文件：建不了目录、开不了文件
    {
        QFile f(strBlocked);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("x");
    }
    rig.add(1, QJsonObject(), strBlocked);
    rig.run(LineCommand::StartContinuous);
    for (int i = 0; i < 3; ++i) rig.feed(true);
    REQUIRE(pumpUntil([&] { return rig.log(1).contains(QStringLiteral("开不了文件")); }, 3000));
    pumpUntil([] { return false; }, 500);   // 20261020 ZJH 等半秒让三条都处理完（插件线程处理三条远不到 1 ms；之后再让目录好）
    CHECK(rig.log(1).count(QStringLiteral("开不了文件")) == 1);   // 20261020 ZJH 评审 A-I1：只报一次
    // 20261020 ZJH 目录好了：下一条写成，报之前漏了几条
    REQUIRE(QFile::remove(strBlocked));
    rig.feed(true);
    REQUIRE(pumpUntil([&] { return rig.log(1).contains(QStringLiteral("之前有 3 条结果没写进文件")); }, 5000));
    CHECK(QDir(strBlocked).entryList(QStringList{QStringLiteral("*.csv")}, QDir::Files).size() == 1);
}

TEST_CASE("Q15f review save results plugin: stopping the instance writes the results still queued") {
    SrRig rig;
    rig.add(1, QJsonObject());
    rig.run(LineCommand::StartContinuous);
    for (int i = 0; i < 50; ++i) rig.feed(true);   // 20261020 ZJH 一口气 50 条（插件线程还没写完）
    rig.pHost->stopInstance(1);                     // 20261020 ZJH 马上停：排着的要写完再关（评审 A-M11）
    CHECK(rig.dataRows() == 50);
    CHECK(rig.log(1).contains(QStringLiteral("关文件（停实例）")));
}
