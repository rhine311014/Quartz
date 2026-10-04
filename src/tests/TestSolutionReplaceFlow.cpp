// 20260907 ZJH 方案拓扑替换：校验通过才替换并置脏、发 flowChanged；无效流程拒绝且原方案不变；未知工位拒绝
#include <doctest/doctest.h>
#include "Logger.h"          // 20261004 ZJH replaceLayout 用例：抓审计行，证明只挪坐标不记审计
#include "PluginHost.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QMutex>
#include <QUuid>
#include <memory>
using namespace quartz::vision;
namespace {
ToolRegistry& registry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
Flow twoNodeFlow() {
    Flow f;
    FlowNode a; a.strName = QStringLiteral("模板"); a.strType = QStringLiteral("Template");
    FlowNode b; b.strName = QStringLiteral("模板 2"); b.strType = QStringLiteral("Template");
    f.nodes = {a, b};
    f.edges = {{QStringLiteral("模板"), QStringLiteral("模板 2")}};
    return f;
}
}
TEST_CASE("Solution::replaceFlow: 有效流程替换、置脏、回调带工位名") {
    Solution s = Solution::makeDefault();
    QStringList lstNotified;
    s.setFlowChanged([&lstNotified](const QString& strStation) { lstNotified << strStation; });
    QString strErr;
    REQUIRE(s.replaceFlow(QStringLiteral("工位1"), twoNodeFlow(), registry(), &strErr));
    CHECK(strErr.isEmpty());
    CHECK(s.isDirty());
    REQUIRE(lstNotified.size() == 1);
    CHECK(lstNotified[0] == QStringLiteral("工位1"));
    REQUIRE(s.station(QStringLiteral("工位1")));
    CHECK(s.station(QStringLiteral("工位1"))->flow.nodes.size() == 2);
    CHECK(s.station(QStringLiteral("工位1"))->flow.edges.size() == 1);
}
TEST_CASE("Solution::replaceFlow: 成环/未登记类型/未知工位都拒绝且原方案不变") {
    Solution s = Solution::makeDefault();
    const qsizetype nBefore = s.station(QStringLiteral("工位1"))->flow.nodes.size();   // 20260929 ZJH 被拒前的节点数
    int nCalls = 0;
    s.setFlowChanged([&nCalls](const QString&) { ++nCalls; });
    Flow cyc = twoNodeFlow();
    cyc.edges.push_back({QStringLiteral("模板 2"), QStringLiteral("模板")});
    QString strErr;
    CHECK_FALSE(s.replaceFlow(QStringLiteral("工位1"), cyc, registry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("环")));
    Flow bad = twoNodeFlow();
    bad.nodes[0].strType = QStringLiteral("NoSuchTool");
    CHECK_FALSE(s.replaceFlow(QStringLiteral("工位1"), bad, registry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("未登记")));
    CHECK_FALSE(s.replaceFlow(QStringLiteral("不存在"), twoNodeFlow(), registry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("工位")));
    CHECK(s.station(QStringLiteral("工位1"))->flow.nodes.size() == nBefore);
    CHECK_FALSE(s.isDirty());
    CHECK(nCalls == 0);
}

// ============================================================================
// 20261004 ZJH 用户 10-04「拖到节点图后直接可以编辑，删除应用到运行按钮」：画布改了就自动同步进方案。
// 只挪卡片位置走 replaceLayout——坐标进方案（关窗存盘），但不记审计、不发 flowChanged（拖一下卡片就记一条审计、
// 运行画面重播种一次左栏都是噪音），参数 / 边 / 启用一个字不动
// ============================================================================

namespace {
struct MemorySink : quartz::foundation::ILogSink {   // 与 TestParamCorrectionLog.cpp 同款：写线程送来的行收进列表
    void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
    QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
    mutable QMutex mutex;
    QStringList lines;
};
struct LoggerFixture {   // 每个用例独立目录，结束时复位单例并删目录
    LoggerFixture() : strDir(QDir::tempPath() + "/quartz_layout_" + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        quartz::foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        quartz::foundation::Logger::instance().addSink(pMem);
        quartz::foundation::LoggerConfig c;
        c.strDir = strDir;
        REQUIRE(quartz::foundation::Logger::instance().start(c));
    }
    ~LoggerFixture() { quartz::foundation::Logger::instance().resetForTests(); QDir(strDir).removeRecursively(); }
    int auditLinesAbout(const QString& strWhat) {   // 落到接收端的审计行里提到 strWhat 的条数
        REQUIRE(quartz::foundation::Logger::instance().flush());
        int n = 0;
        for (const QString& s : pMem->snapshot()) n += (s.contains(QStringLiteral("audit")) && s.contains(strWhat)) ? 1 : 0;
        return n;
    }
    QString strDir;
    std::shared_ptr<MemorySink> pMem;
};
}   // namespace

TEST_CASE("Solution::replaceLayout 10-04: 只换坐标——置脏、不发回调、不记审计；参数与边不动；方案里没有的节点略过") {
    LoggerFixture log;
    Solution s = Solution::makeDefault();
    QString strErr;   // 失败原因
    REQUIRE(s.replaceFlow(QStringLiteral("工位1"), twoNodeFlow(), registry(), &strErr));
    const int nAuditAfterReplace = log.auditLinesAbout(QStringLiteral("流程 工位1"));
    CHECK(nAuditAfterReplace == 1);   // 正向对照：replaceFlow 确实记一条，接收端收得到审计行
    s.clearDirty();
    int nCalls = 0;   // flowChanged 回调次数
    s.setFlowChanged([&nCalls](const QString&) { ++nCalls; });
    const QString strParamsBefore = QString::fromUtf8(QJsonDocument(s.station(QStringLiteral("工位1"))->flow.toJson()).toJson());

    Flow moved = twoNodeFlow();   // 同样两个节点，只是挪了位置；另带一个方案里没有的节点
    moved.nodes[0].dPosX = 120;
    moved.nodes[0].dPosY = 80;
    moved.nodes[1].dPosX = 360;
    moved.nodes[1].dPosY = 80;
    FlowNode ghost;
    ghost.strName = QStringLiteral("还没进方案");
    ghost.strType = QStringLiteral("Template");
    ghost.dPosX = 999;
    moved.nodes.push_back(ghost);
    moved.edges.clear();   // 边不同也不该被抄过去：坐标之外一概不动

    REQUIRE(s.replaceLayout(QStringLiteral("工位1"), moved, &strErr));
    const Flow& live = s.station(QStringLiteral("工位1"))->flow;
    REQUIRE(live.node(QStringLiteral("模板")));
    CHECK(live.node(QStringLiteral("模板"))->dPosX == doctest::Approx(120));
    CHECK(live.node(QStringLiteral("模板"))->dPosY == doctest::Approx(80));
    CHECK(live.node(QStringLiteral("模板 2"))->dPosX == doctest::Approx(360));
    CHECK(live.nodes.size() == 2);   // 方案里没有的节点略过
    CHECK(live.edges.size() == 1);   // 边不动
    CHECK(s.isDirty());              // 关窗要存盘
    CHECK(nCalls == 0);              // 运行画面不必重播种
    CHECK(log.auditLinesAbout(QStringLiteral("流程 工位1")) == nAuditAfterReplace);   // 没有多记审计
    // 坐标之外逐字不变：把坐标改回去再比整份 JSON
    Flow back = live;
    back.node(QStringLiteral("模板"))->dPosX = 0;
    back.node(QStringLiteral("模板"))->dPosY = 0;
    back.node(QStringLiteral("模板 2"))->dPosX = 0;
    back.node(QStringLiteral("模板 2"))->dPosY = 0;
    CHECK(QString::fromUtf8(QJsonDocument(back.toJson()).toJson()) == strParamsBefore);

    // 未知工位：拒绝、说原因
    CHECK_FALSE(s.replaceLayout(QStringLiteral("不存在"), moved, &strErr));
    CHECK(strErr.contains(QStringLiteral("工位")));
}
