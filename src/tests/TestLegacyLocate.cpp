// 20261102 ZJH 第 3 刀 P1（U2 删 BV，用户 11-02 拍 D1）：老方案里的 BV 粗定位节点打开时换成形状匹配（LegacyLocate.h）。
// 钉住四件事：参数怎么换（训练框取整、参考点用原点偏移保住、门限钳位、搜索角翻号）；哪些节点算老的；
// 整份方案换完置脏、告警点名（固定点 / 掩模另说）；装载老文件时真的走到这里
#include <doctest/doctest.h>

#include "LegacyLocate.h"
#include "Logger.h"
#include "PluginHost.h"
#include "RecipeDoc.h"
#include "Solution.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QUuid>
#include <QJsonArray>   // 20261103 ZJH 老方案的通道表
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QVariantMap>
#include <QtMath>   // M_PI

using namespace quartz::vision;

namespace {

// 20261102 ZJH 真插件注册表（装载按规格补参数用）
ToolRegistry& legacyRegistry() {
    static ToolRegistry s_registry;   // 20261102 ZJH 进程内一份
    static bool s_bLoaded = false;    // 20261102 ZJH 只加载一次
    if (!s_bLoaded) {
        PluginHost host;   // 20261102 ZJH 插件宿主
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261102 ZJH 一份区域方式的 BV 参数（框是小数角点，参考点缺省 = 框中心）
quartz::abi::ParamSet regionBv() {
    quartz::abi::ParamSet bv;
    bv.set(QStringLiteral("mode"), QStringLiteral("region"));
    bv.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));   // 20261102 ZJH 接的不是缺省的图像源
    bv.set(QStringLiteral("refImage"), QStringLiteral("assets/ref.png"));
    bv.set(QStringLiteral("maskFile"), QString());
    bv.set(QStringLiteral("modelRoi"), QVariantMap{{QStringLiteral("r1"), 10.4}, {QStringLiteral("c1"), 20.6}, {QStringLiteral("r2"), 50.4}, {QStringLiteral("c2"), 80.6}});
    bv.set(QStringLiteral("modelPointMode"), QStringLiteral("center"));
    bv.set(QStringLiteral("acceptScore"), 0.7);
    bv.set(QStringLiteral("searchAngleLow"), -3.0);    // 20261102 ZJH 区域方式不看搜索角
    bv.set(QStringLiteral("searchAngleHigh"), 7.0);
    bv.set(QStringLiteral("products"), QVariantList{QVariantMap{{QStringLiteral("name"), QStringLiteral("品种2")}}});   // 20261102 ZJH BV 独有、不带
    bv.set(QStringLiteral("timeoutMs"), 9999);         // 20261102 ZJH BV 的，不带
    return bv;
}

// 20261102 ZJH 把日志接到内存里收审计行（同 TestAsmTrunk 的 AsmAuditCapture；结束时复位日志单例并删目录）
struct LegacyAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {   // 20261102 ZJH 写线程送来的行收进列表
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }   // 20261102 ZJH 拷一份
        mutable QMutex mutex;   // 20261102 ZJH 护 lines
        QStringList lines;      // 20261102 ZJH 收到的行
    };
    LegacyAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_legacy_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);                                        // 20261102 ZJH 日志目录
        quartz::foundation::Logger::instance().resetForTests();       // 20261102 ZJH 从干净的单例起
        pMem = std::make_shared<MemorySink>();                        // 20261102 ZJH 收集器
        quartz::foundation::Logger::instance().addSink(pMem);         // 20261102 ZJH 接上
        quartz::foundation::LoggerConfig c;                           // 20261102 ZJH 配置
        c.strDir = strDir;                                            // 20261102 ZJH 写临时目录（不碰真 audit.log）
        REQUIRE(quartz::foundation::Logger::instance().start(c));     // 20261102 ZJH 启动
    }
    ~LegacyAuditCapture() {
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

// 20261102 ZJH 一个节点
FlowNode nodeOf(const QString& strName, const QString& strType, const quartz::abi::ParamSet& ps) {
    FlowNode n;
    n.strName = strName;
    n.strType = strType;
    n.params = ps;
    return n;
}

}   // namespace

TEST_CASE("K3 legacy locate: a region template maps to shape match keys and keeps BV's reference point") {
    const quartz::abi::ParamSet ps = legacyLocateToShapeMatch(regionBv());
    CHECK(ps.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("预处理.image"));   // 20261102 ZJH 输入图连线带过去
    CHECK(ps.value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/ref.png"));
    CHECK_FALSE(ps.contains(QStringLiteral("maskFile")));   // 20261102 ZJH 空的不带
    const QVariantMap roi = ps.value(QStringLiteral("modelRoi")).toMap();
    CHECK(roi.value(QStringLiteral("r1")).toDouble() == 10.0);   // 20261102 ZJH 角点取整
    CHECK(roi.value(QStringLiteral("c1")).toDouble() == 21.0);
    CHECK(roi.value(QStringLiteral("r2")).toDouble() == 50.0);
    CHECK(roi.value(QStringLiteral("c2")).toDouble() == 81.0);
    // 20261102 ZJH BV 报框中心 (30.4, 50.6)；取整后框中心 (30, 51)：偏移补回
    CHECK(ps.value(QStringLiteral("originRow")).toDouble() == doctest::Approx(0.4).epsilon(1e-12));
    CHECK(ps.value(QStringLiteral("originCol")).toDouble() == doctest::Approx(-0.4).epsilon(1e-12));
    CHECK(ps.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.7));
    CHECK_FALSE(ps.contains(QStringLiteral("angleStart")));    // 20261102 ZJH 区域方式没有搜索角：用形状匹配缺省
    CHECK_FALSE(ps.contains(QStringLiteral("angleExtent")));
    for (const char* sz : {"acceptScore", "products", "mode", "modelPointMode", "timeoutMs", "searchAngleLow", "searchAngleHigh"}) {
        INFO(sz);
        CHECK_FALSE(ps.contains(QString::fromLatin1(sz)));      // 20261102 ZJH BV 的键一个不带
    }
    // 20261102 ZJH 指定参考点：偏移 = 指定点 − 取整后框中心
    quartz::abi::ParamSet bvCustom = regionBv();
    bvCustom.set(QStringLiteral("modelPointMode"), QStringLiteral("custom"));
    bvCustom.set(QStringLiteral("modelPointX"), 55.0);   // 20261102 ZJH x 是列
    bvCustom.set(QStringLiteral("modelPointY"), 33.0);   // 20261102 ZJH y 是行
    const quartz::abi::ParamSet psCustom = legacyLocateToShapeMatch(bvCustom);
    CHECK(psCustom.value(QStringLiteral("originRow")).toDouble() == doctest::Approx(3.0).epsilon(1e-12));
    CHECK(psCustom.value(QStringLiteral("originCol")).toDouble() == doctest::Approx(4.0).epsilon(1e-12));
    // 20261102 ZJH 框中心正好是整像素：不写偏移（0 = 缺省）
    quartz::abi::ParamSet bvInt = regionBv();
    bvInt.set(QStringLiteral("modelRoi"), QVariantMap{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 20.0}, {QStringLiteral("r2"), 50.0}, {QStringLiteral("c2"), 80.0}});
    const quartz::abi::ParamSet psInt = legacyLocateToShapeMatch(bvInt);
    CHECK_FALSE(psInt.contains(QStringLiteral("originRow")));
    CHECK_FALSE(psInt.contains(QStringLiteral("originCol")));
    // 20261102 ZJH 门限钳进 0.1–1
    quartz::abi::ParamSet bvLow = regionBv();
    bvLow.set(QStringLiteral("acceptScore"), 0.05);
    CHECK(legacyLocateToShapeMatch(bvLow).value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.1));
    bvLow.set(QStringLiteral("acceptScore"), 1.5);
    CHECK(legacyLocateToShapeMatch(bvLow).value(QStringLiteral("minScore")).toDouble() == doctest::Approx(1.0));
    // 20261102 ZJH 框读不出（缺角点 / 反着的）：不带框、也不带偏移
    quartz::abi::ParamSet bvBad = regionBv();
    bvBad.set(QStringLiteral("modelRoi"), QVariantMap{{QStringLiteral("r1"), 50.0}, {QStringLiteral("c1"), 20.0}, {QStringLiteral("r2"), 10.0}, {QStringLiteral("c2"), 80.0}});
    const quartz::abi::ParamSet psBad = legacyLocateToShapeMatch(bvBad);
    CHECK_FALSE(psBad.contains(QStringLiteral("modelRoi")));
    CHECK_FALSE(psBad.contains(QStringLiteral("originRow")));
}

TEST_CASE("K3 legacy locate: a geometry template turns the rotated box into its bounding box and flips the search angle") {
    quartz::abi::ParamSet bv;
    bv.set(QStringLiteral("mode"), QStringLiteral("geometry"));
    // 20261102 ZJH 中心 (100.3, 200)、转 30°、半长 40 / 半宽 10：外接框半高 40·sin30 + 10·cos30 = 28.660，半宽 40·cos30 + 10·sin30 = 39.641
    bv.set(QStringLiteral("geoRoi"), QVariantMap{{QStringLiteral("row"), 100.3}, {QStringLiteral("col"), 200.0}, {QStringLiteral("phi"), M_PI / 6.0},
                                                 {QStringLiteral("len1"), 40.0}, {QStringLiteral("len2"), 10.0}});
    bv.set(QStringLiteral("modelRoi"), QVariantMap{{QStringLiteral("r1"), 0.0}, {QStringLiteral("c1"), 0.0}, {QStringLiteral("r2"), 5.0}, {QStringLiteral("c2"), 5.0}});   // 20261102 ZJH 几何方式不看区域框
    bv.set(QStringLiteral("acceptScore"), 0.5);
    bv.set(QStringLiteral("searchAngleLow"), -3.0);
    bv.set(QStringLiteral("searchAngleHigh"), 7.0);
    const quartz::abi::ParamSet ps = legacyLocateToShapeMatch(bv);
    const QVariantMap roi = ps.value(QStringLiteral("modelRoi")).toMap();
    CHECK(roi.value(QStringLiteral("r1")).toDouble() == 72.0);    // 20261102 ZJH 71.640 取整
    CHECK(roi.value(QStringLiteral("r2")).toDouble() == 129.0);   // 20261102 ZJH 128.960 取整
    CHECK(roi.value(QStringLiteral("c1")).toDouble() == 160.0);   // 20261102 ZJH 160.359 取整
    CHECK(roi.value(QStringLiteral("c2")).toDouble() == 240.0);   // 20261102 ZJH 239.641 取整
    // 20261102 ZJH 参考点 = 旋转框中心 (100.3, 200)；取整后框中心 (100.5, 200)
    CHECK(ps.value(QStringLiteral("originRow")).toDouble() == doctest::Approx(-0.2).epsilon(1e-9));
    CHECK_FALSE(ps.contains(QStringLiteral("originCol")));
    // 20261102 ZJH BV [−3, 7]（顺时针为正）→ HALCON 起始 −7、范围 10
    CHECK(ps.value(QStringLiteral("angleStart")).toDouble() == doctest::Approx(-7.0));
    CHECK(ps.value(QStringLiteral("angleExtent")).toDouble() == doctest::Approx(10.0));
    CHECK(ps.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.5));
    // 20261102 ZJH 下限比上限大：范围按 0
    bv.set(QStringLiteral("searchAngleLow"), 5.0);
    bv.set(QStringLiteral("searchAngleHigh"), 2.0);
    CHECK(legacyLocateToShapeMatch(bv).value(QStringLiteral("angleExtent")).toDouble() == 0.0);
    // 20261102 ZJH 旋转框缺数：不带框
    bv.set(QStringLiteral("geoRoi"), QVariantMap{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 200.0}});
    CHECK_FALSE(legacyLocateToShapeMatch(bv).contains(QStringLiteral("modelRoi")));
}

TEST_CASE("K3 legacy locate: BvRoughLocate nodes and shape match nodes carrying BV keys count as legacy") {
    CHECK(isLegacyLocateNode(nodeOf(QStringLiteral("Mark"), QStringLiteral("BvRoughLocate"), quartz::abi::ParamSet())));
    CHECK_FALSE(isLegacyLocateNode(nodeOf(QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), legacyLocateToShapeMatch(regionBv()))));   // 20261102 ZJH 换过的不再换
    for (const char* sz : {"acceptScore", "geoRoi", "searchAngleLow", "searchAngleHigh", "products"}) {
        INFO(sz);
        quartz::abi::ParamSet ps;
        ps.set(QString::fromLatin1(sz), 1);
        CHECK(isLegacyLocateNode(nodeOf(QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), ps)));     // 20261102 ZJH 别的配方里存的 BV 那份
        CHECK_FALSE(isLegacyLocateNode(nodeOf(QStringLiteral("Mark"), QStringLiteral("Caliper"), ps)));  // 20261102 ZJH 别的类型不管
    }
}

TEST_CASE("K3 legacy locate: upgrading a solution swaps every legacy node, marks it dirty and warns by name") {
    Solution sol = Solution::makeEmpty(QStringLiteral("老方案"));
    StationDef a;
    a.strName = QStringLiteral("工位A");
    quartz::abi::ParamSet bvFixed = regionBv();
    bvFixed.set(QStringLiteral("mode"), QStringLiteral("fixed"));                  // 20261102 ZJH 固定点方式
    quartz::abi::ParamSet bvMasked = regionBv();
    bvMasked.set(QStringLiteral("maskFile"), QStringLiteral("assets/mask.hobj"));  // 20261102 ZJH 带掩模
    a.flow.nodes = {nodeOf(QStringLiteral("Mark"), QStringLiteral("BvRoughLocate"), regionBv()),
                    nodeOf(QStringLiteral("卡尺"), QStringLiteral("Caliper"), quartz::abi::ParamSet()),
                    nodeOf(QStringLiteral("定点"), QStringLiteral("BvRoughLocate"), bvFixed)};
    StationDef b;
    b.strName = QStringLiteral("工位B");
    quartz::abi::ParamSet psNew = legacyLocateToShapeMatch(regionBv());
    b.flow.nodes = {nodeOf(QStringLiteral("Mark"), QStringLiteral("ShapeMatch"), bvMasked),   // 20261102 ZJH 合成出来的「类型新、参数旧」
                    nodeOf(QStringLiteral("新"), QStringLiteral("ShapeMatch"), psNew)};
    sol.stations = {a, b};
    const QByteArray bCaliper = QJsonDocument(sol.stations[0].flow.nodes[1].params.toJson()).toJson();
    sol.clearDirty();
    QStringList lstWarn;
    CHECK(upgradeLegacyLocateNodes(&sol, &lstWarn) == 3);
    CHECK(sol.isDirty());   // 20261102 ZJH 存盘把形状匹配写回去
    CHECK(sol.stations[0].flow.nodes[0].strType == QStringLiteral("ShapeMatch"));
    CHECK(sol.stations[0].flow.nodes[0].params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("预处理.image"));
    CHECK(sol.stations[0].flow.nodes[1].strType == QStringLiteral("Caliper"));   // 20261102 ZJH 别的节点不动
    CHECK(QJsonDocument(sol.stations[0].flow.nodes[1].params.toJson()).toJson() == bCaliper);
    CHECK(sol.stations[0].flow.nodes[2].strType == QStringLiteral("ShapeMatch"));
    CHECK(sol.stations[1].flow.nodes[0].strType == QStringLiteral("ShapeMatch"));
    CHECK_FALSE(sol.stations[1].flow.nodes[0].params.contains(QStringLiteral("acceptScore")));
    CHECK(sol.stations[1].flow.nodes[0].params.value(QStringLiteral("maskFile")).toString() == QStringLiteral("assets/mask.hobj"));
    CHECK(sol.stations[1].flow.nodes[1].params.toMap() == psNew.toMap());   // 20261102 ZJH 已是形状匹配的不动
    // 20261102 ZJH 告警：一句总的点名三个、要训练；固定点、掩模各一句
    REQUIRE(lstWarn.size() == 3);
    INFO(lstWarn.join(QLatin1Char('\n')).toStdString());
    CHECK(lstWarn[0].contains(QStringLiteral("工位A/Mark")));
    CHECK(lstWarn[0].contains(QStringLiteral("工位A/定点")));
    CHECK(lstWarn[0].contains(QStringLiteral("工位B/Mark")));
    CHECK(lstWarn[0].contains(QStringLiteral("训练")));
    CHECK(lstWarn[1].contains(QStringLiteral("工位A/定点")));
    CHECK(lstWarn[1].contains(QStringLiteral("固定点")));
    CHECK_FALSE(lstWarn[1].contains(QStringLiteral("工位A/Mark")));
    CHECK(lstWarn[2].contains(QStringLiteral("工位B/Mark")));
    CHECK(lstWarn[2].contains(QStringLiteral("掩模")));
    // 20261102 ZJH 再来一遍：没有可换的，不置脏、不告警
    sol.clearDirty();
    lstWarn.clear();
    CHECK(upgradeLegacyLocateNodes(&sol, &lstWarn) == 0);
    CHECK_FALSE(sol.isDirty());
    CHECK(lstWarn.isEmpty());
    CHECK(upgradeLegacyLocateNodes(nullptr, &lstWarn) == 0);   // 20261102 ZJH 空方案
}

TEST_CASE("K3 legacy locate: loading an old plain solution file swaps its BV locate node and says so") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strPath = dir.path() + QStringLiteral("/old.json");
    Solution sol = Solution::makeEmpty(QStringLiteral("老方案"));
    StationDef st;
    st.strName = QStringLiteral("装配1·目标1");
    st.flow.nodes = {nodeOf(QStringLiteral("Mark"), QStringLiteral("BvRoughLocate"), regionBv())};
    sol.stations = {st};
    QString strErr;
    REQUIRE_MESSAGE(sol.save(strPath, &strErr), strErr.toStdString());
    Solution out;
    QStringList lstWarn;
    REQUIRE_MESSAGE(loadSolutionFile(strPath, dir.path() + QStringLiteral("/flows"), legacyRegistry(), &out, &strErr, &lstWarn), strErr.toStdString());
    REQUIRE(out.station(QStringLiteral("装配1·目标1")) != nullptr);
    const FlowNode* pMark = out.station(QStringLiteral("装配1·目标1"))->flow.node(QStringLiteral("Mark"));
    REQUIRE(pMark != nullptr);
    CHECK(pMark->strType == QStringLiteral("ShapeMatch"));
    CHECK(pMark->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.7));
    CHECK(out.isDirty());   // 20261102 ZJH 下次存盘写成形状匹配
    INFO(lstWarn.join(QLatin1Char('\n')).toStdString());
    CHECK(lstWarn.join(QLatin1Char('\n')).contains(QStringLiteral("装配1·目标1/Mark")));
    // 20261102 ZJH 主文件坏了退备份：备份里还是 BV 粗定位，照样换、照样告警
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
    REQUIRE_MESSAGE(loadSolutionFile(strPath2, dir.path() + QStringLiteral("/flows"), legacyRegistry(), &fromBak, &strErr, &lstWarnBak, &lstRecovered), strErr.toStdString());
    CHECK_FALSE(lstRecovered.isEmpty());   // 20261102 ZJH 确实走的备份
    REQUIRE(fromBak.station(QStringLiteral("装配1·目标1")) != nullptr);
    CHECK(fromBak.station(QStringLiteral("装配1·目标1"))->flow.node(QStringLiteral("Mark"))->strType == QStringLiteral("ShapeMatch"));
    CHECK(lstWarnBak.join(QLatin1Char('\n')).contains(QStringLiteral("装配1·目标1/Mark")));
}

// 20261102 ZJH 比对读盘（调用方不要告警：运行画面核盘上内容、模板页取版本）照样换、置脏，但不记审计——
// 否则存盘之前每比对一次就多一条「BV 粗定位换形状匹配」；真装载（要告警）记一条
TEST_CASE("K3 legacy locate: a comparison read (no warning list) converts and marks dirty without an audit line; a real load audits once") {
    LegacyAuditCapture cap;
    const QString strKey = QStringLiteral("BV 粗定位换形状匹配");
    Solution sol = Solution::makeEmpty(QStringLiteral("老方案"));
    StationDef st;
    st.strName = QStringLiteral("工位A");
    st.flow.nodes = {nodeOf(QStringLiteral("Mark"), QStringLiteral("BvRoughLocate"), regionBv())};
    sol.stations = {st};
    Solution solCompare = sol;   // 20261102 ZJH 比对读的那份
    CHECK(upgradeLegacyLocateNodes(&solCompare, nullptr) == 1);
    CHECK(solCompare.stations[0].flow.nodes[0].strType == QStringLiteral("ShapeMatch"));
    CHECK(solCompare.isDirty());
    CHECK(cap.auditCount(strKey) == 0);   // 20261102 ZJH 比对读不记
    QStringList lstWarn;
    CHECK(upgradeLegacyLocateNodes(&sol, &lstWarn) == 1);
    CHECK(cap.auditCount(strKey) == 1);   // 20261102 ZJH 真装载记一条
    CHECK(lstWarn.size() == 1);
}

// 20261103 ZJH 上机准备时发现：换算提醒只进日志，界面上看不到。装载器另交一张换算说明表（pUpgraded），开机 / 换型的调用方挂报警台账。
// 钉住：给了它，换算提醒只进它、不进一般告警；只给一般告警（无头运行）照旧进告警；只给它也算真装载、记审计；
// 两张都不给的比对读照换不记；主文件坏了退备份那条路同样进它
TEST_CASE("K3 legacy load notes: conversion notes go to their own list when one is given, stay in the warning list otherwise, on the main and the backup path") {
    LegacyAuditCapture cap;   // 20261103 ZJH 收审计行
    const QString strKey = QStringLiteral("BV 粗定位换形状匹配");   // 20261103 ZJH 粗定位换算的审计事件名
    QTemporaryDir dir;   // 20261103 ZJH 临时方案目录
    REQUIRE(dir.isValid());
    const QString strFlowDir = dir.path() + QStringLiteral("/flows");   // 20261103 ZJH 流程目录（老的整份方案用不上）
    // 20261103 ZJH 老方案：一个 BV 粗定位节点 + 一条 pcLinkBv 通道（两类换算各出一句）
    Solution sol = Solution::makeEmpty(QStringLiteral("老方案"));
    StationDef st;
    st.strName = QStringLiteral("装配1·目标1");
    st.flow.nodes = {nodeOf(QStringLiteral("Mark"), QStringLiteral("BvRoughLocate"), regionBv())};
    sol.stations = {st};
    const QJsonObject proto{{QStringLiteral("type"), QStringLiteral("pcLinkBv")}};   // 20261103 ZJH BV 口径，其余全缺省（没有没带过去的设置）
    sol.comm = QJsonObject{{QStringLiteral("channels"), QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("kvOld")}, {QStringLiteral("protocol"), proto}}}}};
    const QString strPath = dir.path() + QStringLiteral("/old.json");   // 20261103 ZJH 主文件
    QString strErr;   // 20261103 ZJH 装载原因
    REQUIRE_MESSAGE(sol.save(strPath, &strErr), strErr.toStdString());
    const QString strMark = QStringLiteral("装配1·目标1/Mark");   // 20261103 ZJH 粗定位换算点的名
    const QString strChannel = QStringLiteral("kvOld");            // 20261103 ZJH 通道换算点的名

    // 20261103 ZJH ① 两张都给（开机 / 换型）：换算提醒只进换算说明，一般告警里没有
    {
        Solution out;
        QStringList lstWarn;       // 20261103 ZJH 一般告警
        QStringList lstUpgraded;   // 20261103 ZJH 换算说明
        REQUIRE_MESSAGE(loadSolutionFile(strPath, strFlowDir, legacyRegistry(), &out, &strErr, &lstWarn, nullptr, nullptr, nullptr, &lstUpgraded), strErr.toStdString());   // 20261103 ZJH 第 9 个是摘退役节点的 pRetired（两刀合并）
        const std::string strUpg = lstUpgraded.join(QLatin1Char('\n')).toStdString();   // 20261103 ZJH 先拷出来再给 INFO（INFO 是惰性的）
        const std::string strWarn = lstWarn.join(QLatin1Char('\n')).toStdString();
        INFO(strUpg);
        INFO(strWarn);
        CHECK(lstUpgraded.size() == 2);   // 20261103 ZJH 粗定位一句、通道一句
        CHECK(lstUpgraded.join(QLatin1Char('\n')).contains(strMark));
        CHECK(lstUpgraded.join(QLatin1Char('\n')).contains(strChannel));
        CHECK_FALSE(lstWarn.join(QLatin1Char('\n')).contains(strMark));      // 20261103 ZJH 不重复进一般告警
        CHECK_FALSE(lstWarn.join(QLatin1Char('\n')).contains(strChannel));
        CHECK(out.isDirty());   // 20261103 ZJH 照样置脏
        CHECK(cap.auditCount(strKey) == 1);   // 20261103 ZJH 真装载记一条
    }
    // 20261103 ZJH ② 只给一般告警（无头运行）：换算提醒照旧进一般告警
    {
        Solution out;
        QStringList lstWarn;
        REQUIRE_MESSAGE(loadSolutionFile(strPath, strFlowDir, legacyRegistry(), &out, &strErr, &lstWarn), strErr.toStdString());
        const std::string strWarn = lstWarn.join(QLatin1Char('\n')).toStdString();
        INFO(strWarn);
        CHECK(lstWarn.join(QLatin1Char('\n')).contains(strMark));
        CHECK(lstWarn.join(QLatin1Char('\n')).contains(strChannel));
        CHECK(cap.auditCount(strKey) == 2);
    }
    // 20261103 ZJH ③ 只给换算说明：也是真装载，记审计
    {
        Solution out;
        QStringList lstUpgraded;
        REQUIRE_MESSAGE(loadSolutionFile(strPath, strFlowDir, legacyRegistry(), &out, &strErr, nullptr, nullptr, nullptr, nullptr, &lstUpgraded), strErr.toStdString());
        CHECK(lstUpgraded.size() == 2);
        CHECK(cap.auditCount(strKey) == 3);
    }
    // 20261103 ZJH ④ 两张都不给（比对读）：照换、置脏，不记审计
    {
        Solution out;
        REQUIRE_MESSAGE(loadSolutionFile(strPath, strFlowDir, legacyRegistry(), &out, &strErr), strErr.toStdString());
        REQUIRE(out.station(QStringLiteral("装配1·目标1")) != nullptr);
        CHECK(out.station(QStringLiteral("装配1·目标1"))->flow.node(QStringLiteral("Mark"))->strType == QStringLiteral("ShapeMatch"));
        CHECK(out.isDirty());
        CHECK(cap.auditCount(strKey) == 3);   // 20261103 ZJH 没多
    }
    // 20261103 ZJH ⑤ 主文件坏了退备份：备份里的老方案换算提醒同样只进换算说明
    const QString strPath2 = dir.path() + QStringLiteral("/old2.json");
    REQUIRE_MESSAGE(sol.save(strPath2, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(sol.save(strPath2, &strErr), strErr.toStdString());   // 20261103 ZJH 第二次存：上一版留成 .bak
    {
        QFile f(strPath2);   // 20261103 ZJH 把主文件写坏
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("{ not json");
    }
    Solution fromBak;
    QStringList lstWarnBak;      // 20261103 ZJH 一般告警
    QStringList lstRecovered;    // 20261103 ZJH 给了 = 允许退备份
    QStringList lstUpgradedBak;  // 20261103 ZJH 换算说明
    REQUIRE_MESSAGE(loadSolutionFile(strPath2, strFlowDir, legacyRegistry(), &fromBak, &strErr, &lstWarnBak, &lstRecovered, nullptr, nullptr, &lstUpgradedBak), strErr.toStdString());
    CHECK_FALSE(lstRecovered.isEmpty());   // 20261103 ZJH 确实走的备份
    const std::string strUpgBak = lstUpgradedBak.join(QLatin1Char('\n')).toStdString();
    INFO(strUpgBak);
    CHECK(lstUpgradedBak.size() == 2);
    CHECK(lstUpgradedBak.join(QLatin1Char('\n')).contains(strMark));
    CHECK_FALSE(lstWarnBak.join(QLatin1Char('\n')).contains(strMark));
    CHECK_FALSE(lstWarnBak.join(QLatin1Char('\n')).contains(strChannel));
}

// 20261103 ZJH 两刀合并（删 BV 第 3 刀 + 修复分支「位置修正整个删掉」）：老方案里 BV 粗定位后面挂着位置修正（BV 时代常见的「粗定位 → 位置修正 → 测量」）。
// 装载器先换算、后摘退役节点——摘位置修正时提醒要点名下游跟谁（baseProducerOf），得先把 BV 粗定位换成形状匹配才认得出它是基准提供者；
// 顺序反了，提醒会错说成「上游没有匹配，下游按图像坐标量」
TEST_CASE("K3 legacy load order: a BV locate node followed by a retired fixture is converted first, so the fixture note names it as the base producer") {
    QTemporaryDir dir;   // 20261103 ZJH 临时方案目录
    REQUIRE(dir.isValid());
    // 20261103 ZJH 老方案：图像源 → Mark（BV 粗定位）→ 位置修正 → 卡尺
    Solution sol = Solution::makeEmpty(QStringLiteral("老方案"));
    StationDef st;
    st.strName = QStringLiteral("工位1");
    st.flow.nodes = {nodeOf(QStringLiteral("图像源"), QStringLiteral("ImageSource"), quartz::abi::ParamSet()),
                     nodeOf(QStringLiteral("Mark"), QStringLiteral("BvRoughLocate"), regionBv()),
                     nodeOf(QStringLiteral("位置修正"), QStringLiteral("Fixture"), quartz::abi::ParamSet()),
                     nodeOf(QStringLiteral("卡尺"), QStringLiteral("Caliper"), quartz::abi::ParamSet())};
    st.flow.edges = {FlowEdge{QStringLiteral("图像源"), QStringLiteral("Mark"), QString()},
                     FlowEdge{QStringLiteral("Mark"), QStringLiteral("位置修正"), QString()},
                     FlowEdge{QStringLiteral("位置修正"), QStringLiteral("卡尺"), QString()}};
    sol.stations = {st};
    const QString strPath = dir.path() + QStringLiteral("/old.json");   // 20261103 ZJH 主文件
    QString strErr;   // 20261103 ZJH 装载原因
    REQUIRE_MESSAGE(sol.save(strPath, &strErr), strErr.toStdString());
    Solution out;
    QStringList lstWarn;       // 20261103 ZJH 一般告警
    QStringList lstRetired;    // 20261103 ZJH 摘掉的退役节点
    QStringList lstUpgraded;   // 20261103 ZJH 换算说明
    REQUIRE_MESSAGE(loadSolutionFile(strPath, dir.path() + QStringLiteral("/flows"), legacyRegistry(), &out, &strErr, &lstWarn, nullptr, nullptr, &lstRetired, &lstUpgraded),
                    strErr.toStdString());
    const StationDef* pSt = out.station(QStringLiteral("工位1"));   // 20261103 ZJH 读出来的工位
    REQUIRE(pSt != nullptr);
    REQUIRE(pSt->flow.node(QStringLiteral("Mark")) != nullptr);
    CHECK(pSt->flow.node(QStringLiteral("Mark"))->strType == QStringLiteral("ShapeMatch"));   // 20261103 ZJH ① 换算了
    CHECK(pSt->flow.node(QStringLiteral("位置修正")) == nullptr);                               // 20261103 ZJH ② 摘掉了
    CHECK(pSt->flow.predecessors(QStringLiteral("卡尺")) == QStringList{QStringLiteral("Mark")});   // 20261103 ZJH ③ 前后接上
    CHECK(lstUpgraded.size() == 1);   // 20261103 ZJH ④ 换算一句（只有粗定位）
    const std::string strRet = lstRetired.join(QLatin1Char('\n')).toStdString();   // 20261103 ZJH 先拷出来再给 INFO（INFO 是惰性的）
    INFO(strRet);
    REQUIRE(lstRetired.size() == 1);
    CHECK(lstRetired.first().contains(QStringLiteral("「Mark」")));   // 20261103 ZJH ⑤ 提醒点名下游改跟 Mark（换算在前才认得出）
    // 20261103 ZJH ⑥ 主文件坏了退备份：同样先换算、后摘
    const QString strPath2 = dir.path() + QStringLiteral("/old2.json");
    REQUIRE_MESSAGE(sol.save(strPath2, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(sol.save(strPath2, &strErr), strErr.toStdString());   // 20261103 ZJH 第二次存：上一版留成 .bak
    {
        QFile f(strPath2);   // 20261103 ZJH 把主文件写坏
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("{ not json");
    }
    Solution fromBak;
    QStringList lstWarnBak;       // 20261103 ZJH 一般告警
    QStringList lstRecovered;     // 20261103 ZJH 给了 = 允许退备份
    QStringList lstRetiredBak;    // 20261103 ZJH 摘掉的退役节点
    QStringList lstUpgradedBak;   // 20261103 ZJH 换算说明
    REQUIRE_MESSAGE(loadSolutionFile(strPath2, dir.path() + QStringLiteral("/flows"), legacyRegistry(), &fromBak, &strErr, &lstWarnBak, &lstRecovered, nullptr,
                                     &lstRetiredBak, &lstUpgradedBak),
                    strErr.toStdString());
    CHECK_FALSE(lstRecovered.isEmpty());   // 20261103 ZJH 确实走的备份
    CHECK(lstUpgradedBak.size() == 1);
    const std::string strRetBak = lstRetiredBak.join(QLatin1Char('\n')).toStdString();   // 20261103 ZJH 先拷出来再给 INFO
    INFO(strRetBak);
    REQUIRE(lstRetiredBak.size() == 1);
    CHECK(lstRetiredBak.first().contains(QStringLiteral("「Mark」")));
}
