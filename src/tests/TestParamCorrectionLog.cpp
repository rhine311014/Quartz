// 20260914 ZJH 参数钳位落日志（validateParams，ToolHelpers.h）。三组用例：
//   ① 越界值被钳位时必须落一条 WARN，模块名是算子类型名、正文点名键与前后值；合法值不落。
//   ② 拒绝路径（枚举值不在表内）**不落 WARN**：按契约「io 与 pCorrections 一个字都没动过」，
//      没东西可记，落了反而误导——用户看到的应当是 applyParams 的拒绝原因。
//   ③ **哨兵纪律**：遍历注册表里全部算子的 specs，Int/Double 的 varDefault 必须落在 [varMin,varMax] 内。
//      这一条是 ① 能安心开着的前提：FlowEngine::instantiate() 第一次 validate 填缺省、applyParams 第二次
//      validate 钳位（FitLineParams.cpp 记过这个两级钳制），缺省值本身越界的话每次装载都会刷一条假 WARN，
//      现场很快就会把这条日志当噪音过滤掉——那时它就什么都守不住了。
#include <doctest/doctest.h>
#include "Logger.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ParamSpec.h"
#include <QCoreApplication>
#include <QDir>
#include <QMutex>
#include <QStringList>
#include <QUuid>
#include <QVariantMap>
#include <memory>
using namespace quartz::vision;
using namespace quartz::abi;
using namespace quartz::foundation;
namespace {
struct MemorySink : ILogSink {   // 与 TestLogger.cpp 同款：写线程送来的行收进列表
    void write(const LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
    QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
    mutable QMutex mutex;
    QStringList lines;
};
struct LoggerFixture {           // 每个用例独立目录，结束时复位单例并删目录
    LoggerFixture() : strDir(QDir::tempPath() + "/quartz_pcl_" + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        Logger::instance().addSink(pMem);
        LoggerConfig c; c.strDir = strDir; c.minLevel = LogLevel::Warn;
        REQUIRE(Logger::instance().start(c));
    }
    ~LoggerFixture() { Logger::instance().resetForTests(); QDir(strDir).removeRecursively(); }
    QStringList warnLines() { REQUIRE(Logger::instance().flush()); return pMem->snapshot(); }
    QString strDir;
    std::shared_ptr<MemorySink> pMem;
};
void loadAll(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
}
}   // namespace

TEST_CASE("参数钳位日志: 越界值落一条 WARN 点名键与前后值；合法值不落") {
    LoggerFixture fx;
    ToolRegistry registry; loadAll(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("Gray"));
    REQUIRE(pTool);
    QString strErr;
    ParamSet ps;
    ps.set("shape", QStringLiteral("rect1"));
    ps.set("percent", 99.0);   // 浓淡 percent 的 varMax 是 50：必被钳成 50
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    QStringList lst = fx.warnLines();
    REQUIRE(lst.size() == 1);
    const std::string strWarn0 = lst[0].toStdString();   // 20261103 ZJH 先拷出来：INFO 是惰性的，下面 lst 被重新赋值后再有断言失败时会回头对新 lst 取 [0]（变短就越界、Debug 断言弹框挂住整个进程）
    INFO(strWarn0);
    CHECK(lst[0].contains(QStringLiteral("[WARN ] [Gray]")));
    CHECK(lst[0].contains(QStringLiteral("参数越界已钳位")));
    CHECK(lst[0].contains(QStringLiteral("percent: 99 -> 50")));

    // 合法值：一条都不落（缺键填缺省不算修正，所以只给一个键也不会刷屏）
    ps.set("percent", 10.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    lst = fx.warnLines();
    CHECK(lst.size() == 1);

    // 两个键同时越界：一条 WARN 里用「; 」并列，不是两条
    ps.set("percent", -3.0);
    ps.set("valueMax", 5e9);   // varMax 1e9
    REQUIRE(pTool->applyParams(ps, &strErr));
    lst = fx.warnLines();
    REQUIRE(lst.size() == 2);
    INFO(lst[1].toStdString());
    CHECK(lst[1].contains(QStringLiteral("percent: -3 -> 0")));
    CHECK(lst[1].contains(QStringLiteral("valueMax: 5e+09 -> 1e+09")));
}

TEST_CASE("参数钳位日志: 拒绝路径不落 WARN——没东西被改，拒绝原因走 applyParams 的出参") {
    LoggerFixture fx;
    ToolRegistry registry; loadAll(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("Gray"));
    REQUIRE(pTool);
    QString strErr;
    ParamSet ps;
    ps.set("shape", QStringLiteral("不存在的形状"));   // 枚举不在表内 → validate 拒绝
    ps.set("percent", 99.0);                            // 同时带一个本会被钳位的键：拒绝时它也不该被记
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("不在枚举表内")));
    CHECK(fx.warnLines().isEmpty());
}

TEST_CASE("参数钳位日志: 哨兵纪律——全部算子的 Int/Double 缺省值都落在 [varMin,varMax] 内") {
    ToolRegistry registry; loadAll(registry);
    const QStringList lstTypes = registry.typeNames();
    REQUIRE(lstTypes.size() >= 27);
    int nChecked = 0;
    for (const QString& strType : lstTypes) {
        std::unique_ptr<ITool> pTool = registry.create(strType);
        REQUIRE(pTool);
        for (const ParamSpec& s : pTool->paramSpecs()) {
            if (s.type != ParamType::Int && s.type != ParamType::Double) continue;
            if (!s.varMin.isValid() && !s.varMax.isValid()) continue;
            const double d = s.varDefault.toDouble();
            INFO(strType.toStdString() << "." << s.strKey.toStdString() << " 缺省 " << d
                 << " 区间 [" << s.varMin.toDouble() << ", " << s.varMax.toDouble() << "]");
            if (s.varMin.isValid()) CHECK(d >= s.varMin.toDouble());
            if (s.varMax.isValid()) CHECK(d <= s.varMax.toDouble());
            ++nChecked;
        }
    }
    INFO("核过 " << nChecked << " 个数值参数");
    CHECK(nChecked > 100);
}
