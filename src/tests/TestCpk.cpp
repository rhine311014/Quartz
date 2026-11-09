// 20261109 ZJH CPK 统计 P1（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md）：统计项 / 规格的存取与撤销、能力计算、抽值、页签数据层。
//
// 为什么非测不可：
//   · 能力计算里最容易错的是口径——σ 用哪一个（Cpk 组内 MR̄/d₂、Ppk 整体 n−1）、中心取什么（这段的均值）、单侧只算有的那一侧；
//     这些照不出「自洽往返」式的判据，只能拿手算值逐项钉住；
//   · 规格存在配方：合成方案要带进来、存盘要写回配方、流程文件不能带，换到没填规格的配方要清掉——漏一处就会拿别的产品的规格算 Cpk；
//   · 改规格要能撤销，又不能因为它重装整条线（撤 / 重做只差 CPK 键时不算结构）；
//   · 页签的数据层：最近 N 件的窗口、今天零点的窗口、回填途中来的件接在库数据后面、改规格当场重算。
// 用例名以「CPK1 」开头（ASCII，变异脚本按它过滤）
// 20261109 ZJH P2 加「CPK2 」开头的：三类取值（检查项 / 工具字段 / 对位结果）、随件落盘的数（抄值口径、选中组）、方案的「统计项变了」回调、
// 页签按件的墙钟认件（今天窗口）、回填与来件交界不丢不重
// 20261109 ZJH P3 加「CPK3 」开头的：班次（合法性、存取、某时刻属于哪班——跨零点 / 跨日 / 三班 / 空档、某班某日的时刻段）、
// 统计页筛选 → 读库请求（时刻段、配方、工位、班次）、直方图（Sturges 分箱、正态曲线的均值与 σ）、只差 CPK 的撤销步、页签「本班」范围
#include <doctest/doctest.h>

#include "CpkConfig.h"     // 被测：统计项 / 规格
#include "CpkHistogram.h"  // 20261109 ZJH P3 被测：直方图分箱与正态曲线
#include "CpkShifts.h"     // 20261109 ZJH P3 被测：班次、时间段 → 读库请求
#include "CpkStats.h"      // 被测：能力计算、抽值
#include "CpkStore.h"      // 被测：页签数据层
#include "DisplayPack.h"   // 记录里的检查项
#include "PluginHost.h"    // 真算子注册表（合成要按规格补参数）
#include "RecipeDoc.h"     // 合成 / 存盘 / 装载
#include "RecordView.h"    // 运行时的一件
#include "ResultTable.h"   // 20261109 ZJH P2：随件落盘的数从结果表抄
#include "Solution.h"
#include "StationRunner.h" // 20261109 ZJH P2 被测：captureRecordValues
#include "ToolRegistry.h"
#include "UndoSession.h"   // 撤销

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>
#include <atomic>
#include <cmath>
#include <limits>
#include <memory>

using namespace quartz;
using namespace quartz::ui;
using namespace quartz::vision;

namespace {

// 20261109 ZJH 一组偏心的五个值（手算：均值 10.2；移动极差 0.2 0.1 0.2 0.4 → MR̄ 0.225；离差平方和 0.10 → 整体 σ = √0.025）
const QVector<double> kOffCentre{10.1, 10.3, 10.2, 10.4, 10.0};

// 20261109 ZJH 一条规格
CpkSpec spec(double dLsl, double dUsl, double dTarget = 1.33) {
    CpkSpec s;           // 20261109 ZJH 缺省两侧不限
    s.dLsl = dLsl;       // 20261109 ZJH 下限
    s.dUsl = dUsl;       // 20261109 ZJH 上限
    s.dTarget = dTarget; // 20261109 ZJH 门槛
    return s;
}

// 20261109 ZJH 30 个值：10.0、10.2 交替（手算：均值 10.1；MR 恒 0.2 → σ组内 = 0.2/1.128；离差 ±0.1 → 平方和 0.3、整体 σ = √(0.3/29)）
QVector<double> alternating30() {
    QVector<double> vec;
    for (int i = 0; i < 30; ++i) vec << (i % 2 == 0 ? 10.0 : 10.2);
    return vec;
}

// 20261109 ZJH 一条检查项
abi::CheckItem chk(const QString& strNode, const QString& strName, double dValue, int nInstance = -1, bool bCavity = false) {
    abi::CheckItem c;
    c.strNode = strNode;
    c.strName = strName;
    c.dValue = dValue;
    c.nInstance = nInstance;
    c.bCavity = bCavity;
    c.strUnit = QStringLiteral("mm");
    return c;
}

// 20261109 ZJH 运行时的一件
RecordView view(const QString& strStation, const QVector<abi::CheckItem>& vecItems, bool bAborted = false, bool bHasFrame = true) {
    RecordView v;
    v.strStation = strStation;
    v.bAborted = bAborted;
    v.bHasFrame = bHasFrame;
    auto pPack = std::make_shared<DisplayPack>();
    pPack->items = vecItems;
    v.pDisplay = pPack;
    return v;
}

// 20261109 ZJH 一条检查项类统计项
CpkItem cpkItem(const QString& strId, const QString& strStation, const QString& strNode, const QString& strKey) {
    CpkItem it;
    it.strId = strId;
    it.strStation = strStation;
    it.eKind = CpkKind::CheckItem;
    it.strNode = strNode;
    it.strKey = strKey;
    it.strUnit = QStringLiteral("mm");
    return it;
}

// 20261109 ZJH 两个工位（S1、S2）的空方案
Solution twoStations() {
    Solution s = Solution::makeEmpty(QStringLiteral("cpk"));
    for (const char* sz : {"S1", "S2"}) {
        StationDef st;
        st.strName = QString::fromLatin1(sz);
        s.stations << st;
    }
    s.clearDirty();
    return s;
}

// 20261109 ZJH 真算子注册表（同 TestRecipeDoc）
ToolRegistry& cpkRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261109 ZJH 等数据层后台活与合并的 changed 都了结（最多 5 s）
bool waitIdle(const CpkStore& store, int nMs = 5000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (store.idle()) return true;
        QThread::msleep(5);
    }
    return store.idle();
}

}   // namespace

// ============================================================================
// 能力计算（手算值）
// ============================================================================

TEST_CASE("CPK1 computeCpk two-sided off-centre: centre is the segment mean, Cpk uses MR-bar/d2, Ppk uses the n-1 sigma") {
    const CpkResult r = computeCpk(kOffCentre, spec(9.5, 10.5));
    CHECK(r.n == 5);
    CHECK(r.dMean == doctest::Approx(10.2).epsilon(1e-12));
    CHECK(r.dSigmaWithin == doctest::Approx(0.19946808510638298).epsilon(1e-12));   // 20261109 ZJH 0.225 / 1.128
    CHECK(r.dSigmaOverall == doctest::Approx(0.15811388300841897).epsilon(1e-12));  // 20261109 ZJH √(0.10 / 4)
    REQUIRE(r.bHasCp);
    CHECK(r.dCp == doctest::Approx(0.8355555555555556).epsilon(1e-12));     // 20261109 ZJH 1 / (6 × 0.225 / 1.128) = 1.128 / 1.35
    REQUIRE(r.bHasCpk);
    CHECK(r.dCpk == doctest::Approx(0.5013333333333333).epsilon(1e-12));    // 20261109 ZJH 近上限那一侧：0.3 × 1.128 / 0.675
    REQUIRE(r.bHasPp);
    CHECK(r.dPp == doctest::Approx(1.0540925533894598).epsilon(1e-12));     // 20261109 ZJH 1 / (6 √0.025)
    REQUIRE(r.bHasPpk);
    CHECK(r.dPpk == doctest::Approx(0.6324555320336759).epsilon(1e-12));    // 20261109 ZJH 0.3 / (3 √0.025)
    CHECK_FALSE(r.bOneSided);
    CHECK(r.dMin == doctest::Approx(10.0));
    CHECK(r.dMax == doctest::Approx(10.4));
    CHECK(r.nOutOfSpec == 0);
    CHECK(r.eStatus == CpkStatus::FewSamples);   // 20261109 ZJH n = 5 < 30：数字照出、状态样本少
}

TEST_CASE("CPK1 computeCpk one-sided specs: only the side that is set counts, Cp and Pp are not shown") {
    const CpkResult rUp = computeCpk(kOffCentre, spec(-1e9, 10.5));   // 20261109 ZJH 只有上限
    CHECK(rUp.bOneSided);
    CHECK_FALSE(rUp.bHasCp);
    CHECK_FALSE(rUp.bHasPp);
    REQUIRE(rUp.bHasCpk);
    CHECK(rUp.dCpk == doctest::Approx(0.5013333333333333).epsilon(1e-12));   // 20261109 ZJH (10.5 − 10.2) / 3σ组内
    REQUIRE(rUp.bHasPpk);
    CHECK(rUp.dPpk == doctest::Approx(0.6324555320336759).epsilon(1e-12));   // 20261109 ZJH (10.5 − 10.2) / 3σ整体
    const CpkResult rLow = computeCpk(kOffCentre, spec(10.0, 1e9));   // 20261109 ZJH 只有下限
    CHECK(rLow.bOneSided);
    REQUIRE(rLow.bHasCpk);
    CHECK(rLow.dCpk == doctest::Approx(0.3342222222222222).epsilon(1e-12));   // 20261109 ZJH (10.2 − 10.0) × 1.128 / 0.675
    REQUIRE(rLow.bHasPpk);
    CHECK(rLow.dPpk == doctest::Approx(0.4216370213557839).epsilon(1e-12));   // 20261109 ZJH 0.2 / (3 √0.025)
    CHECK(rLow.nOutOfSpec == 0);   // 20261109 ZJH 10.0 = 下限：不算超
}

TEST_CASE("CPK1 computeCpk status order: no data, no spec, bad spec, few samples, below target, ok") {
    CHECK(computeCpk({}, spec(9.0, 11.0)).eStatus == CpkStatus::NoData);
    const CpkResult rNoSpec = computeCpk(alternating30(), CpkSpec());   // 20261109 ZJH 没填规格：只出 n / 均值 / σ
    CHECK(rNoSpec.eStatus == CpkStatus::NoSpec);
    CHECK(rNoSpec.n == 30);
    CHECK(rNoSpec.dMean == doctest::Approx(10.1).epsilon(1e-12));
    CHECK(rNoSpec.dSigmaWithin == doctest::Approx(0.2 / 1.128).epsilon(1e-12));
    CHECK_FALSE(rNoSpec.bHasCpk);
    const CpkResult rBad = computeCpk(alternating30(), spec(10.5, 9.5));   // 20261109 ZJH LSL ≥ USL
    CHECK(rBad.eStatus == CpkStatus::BadSpec);
    CHECK_FALSE(rBad.bHasCpk);
    CHECK_FALSE(rBad.bHasCp);
    CHECK(computeCpk(alternating30(), spec(10.0, 10.0)).eStatus == CpkStatus::BadSpec);   // 20261109 ZJH 相等也无效
    QVector<double> vec29 = alternating30();
    vec29.removeLast();
    CHECK(computeCpk(vec29, spec(9.5, 10.7)).eStatus == CpkStatus::FewSamples);   // 20261109 ZJH 29 个：样本少
    // 20261109 ZJH 30 个：Cpk = 0.6 / (3 × 0.2 / 1.128) = 1.128 —— 门槛 1.33 不达标、门槛 1.0 达标
    const CpkResult rLow = computeCpk(alternating30(), spec(9.5, 10.7));
    REQUIRE(rLow.bHasCpk);
    CHECK(rLow.dCpk == doctest::Approx(1.128).epsilon(1e-12));
    CHECK(rLow.dPpk == doctest::Approx(0.6 / (3.0 * std::sqrt(0.3 / 29.0))).epsilon(1e-12));
    CHECK(rLow.eStatus == CpkStatus::BelowTarget);
    CHECK(computeCpk(alternating30(), spec(9.5, 10.7, 1.0)).eStatus == CpkStatus::Ok);
    CHECK(computeCpk(alternating30(), spec(9.5, 10.7, 1.12)).eStatus == CpkStatus::Ok);            // 20261109 ZJH 门槛紧贴在 Cpk 下面：达标
    CHECK(computeCpk(alternating30(), spec(9.5, 10.7, 1.13)).eStatus == CpkStatus::BelowTarget);   // 20261109 ZJH 门槛紧贴在 Cpk 上面：低于门槛
    CHECK(cpkStatusText(CpkStatus::BelowTarget) == QStringLiteral("低于门槛"));
    CHECK(cpkStatusText(CpkStatus::FewSamples) == QStringLiteral("样本少"));
}

TEST_CASE("CPK1 computeCpk constant series: sigma 0 hides Cpk and Ppk; all in spec is ok, all out is below target") {
    const QVector<double> vecIn(30, 10.0);   // 20261109 ZJH 30 个一样的值
    const CpkResult rIn = computeCpk(vecIn, spec(9.0, 11.0));
    CHECK(rIn.n == 30);
    CHECK(rIn.dSigmaWithin == 0.0);
    CHECK(rIn.dSigmaOverall == 0.0);
    CHECK_FALSE(rIn.bHasCpk);
    CHECK_FALSE(rIn.bHasPpk);
    CHECK(rIn.eStatus == CpkStatus::Ok);
    const CpkResult rOut = computeCpk(QVector<double>(30, 12.0), spec(9.0, 11.0));
    CHECK(rOut.nOutOfSpec == 30);
    CHECK(rOut.eStatus == CpkStatus::BelowTarget);
    const CpkResult rOne = computeCpk({10.0}, spec(9.0, 11.0));   // 20261109 ZJH 一个值：均值就是它，σ 为 0
    CHECK(rOne.n == 1);
    CHECK(rOne.dMean == doctest::Approx(10.0));
    CHECK_FALSE(rOne.bHasCpk);
}

TEST_CASE("CPK1 computeCpk out-of-spec count: a value on the limit is in spec; NaN and inf do not count") {
    const double dNan = std::numeric_limits<double>::quiet_NaN();
    const double dInf = std::numeric_limits<double>::infinity();
    const CpkResult r = computeCpk({9.5, 10.5, 10.6, 9.4, dNan, dInf}, spec(9.5, 10.5));
    CHECK(r.n == 4);
    CHECK(r.nOutOfSpec == 2);
    CHECK(r.dMin == doctest::Approx(9.4));
    CHECK(r.dMax == doctest::Approx(10.6));
}

// ============================================================================
// 统计项 / 规格的存取
// ============================================================================

TEST_CASE("CPK1 item and spec JSON round trip keeps unknown keys; a one-sided spec writes one side; an old station or solution has none") {
    CpkItem it = cpkItem(QStringLiteral("c1"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径"));
    it.strName = QStringLiteral("孔径");
    it.extra.insert(QStringLiteral("future"), 7);
    const QJsonObject o = it.toJson();
    CHECK_FALSE(o.contains(QStringLiteral("station")));   // 20261109 ZJH 工位不存盘
    CHECK(o.value(QStringLiteral("kind")).toString() == QStringLiteral("check"));
    CpkItem back;
    REQUIRE(CpkItem::fromJson(o, &back));
    back.strStation = QStringLiteral("S1");
    CHECK(back == it);
    CHECK(back.extra.value(QStringLiteral("future")).toInt() == 7);
    CHECK(back.displayName() == QStringLiteral("孔径"));
    back.strName.clear();
    CHECK(back.displayName() == QStringLiteral("找圆 · 直径"));
    QJsonObject oBad = o;
    oBad.insert(QStringLiteral("kind"), QStringLiteral("hologram"));   // 20261109 ZJH 新版本才有的种类
    CHECK_FALSE(CpkItem::fromJson(oBad, &back));
    oBad = o;
    oBad.remove(QStringLiteral("id"));
    CHECK_FALSE(CpkItem::fromJson(oBad, &back));

    CpkSpec s = spec(-1e9, 10.5, 1.67);
    s.extra.insert(QStringLiteral("note"), QStringLiteral("x"));
    const QJsonObject os = s.toJson();
    CHECK_FALSE(os.contains(QStringLiteral("lsl")));
    CHECK(os.value(QStringLiteral("usl")).toDouble() == doctest::Approx(10.5));
    CHECK(CpkSpec::fromJson(os) == s);
    CHECK(CpkSpec::fromJson(QJsonObject{{QStringLiteral("target"), -1}}).dTarget == doctest::Approx(kCpkDefaultTarget));   // 20261109 ZJH 非正门槛：缺省
    CHECK(CpkSpec::fromJson(QJsonObject{{QStringLiteral("lsl"), QJsonValue()}}).hasLsl() == false);   // 20261109 ZJH null：不限

    Solution sol = twoStations();
    CHECK(cpkItemsOf(sol).isEmpty());
    CHECK(cpkSpecsOf(sol).isEmpty());
    const QJsonObject oSol = sol.toJson();
    CHECK_FALSE(oSol.contains(QLatin1String(kCpkSpecsKey)));
}

TEST_CASE("CPK1 setCpkItems: refuses an unknown station or a duplicate id, keeps unreadable entries, drops the key when empty, marks dirty only on change") {
    Solution sol = twoStations();
    QString strErr;
    CHECK_FALSE(setCpkItems(sol, QStringLiteral("S9"), {}, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    const CpkItem a = cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径"));
    const CpkItem b = cpkItem(QStringLiteral("cB"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("圆度"));
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {a, b}, &strErr));
    CHECK(sol.isDirty());
    CHECK(cpkItemsOf(sol) == QVector<CpkItem>{a, b});
    CHECK(sol.stations[0].extra.value(QLatin1String(kCpkItemsKey)).toArray().size() == 2);
    // 20261109 ZJH 与别的工位撞 id、本组里重复、id 空：都拒、方案不动
    CHECK_FALSE(setCpkItems(sol, QStringLiteral("S2"), {cpkItem(QStringLiteral("cA"), QStringLiteral("S2"), QStringLiteral("n"), QStringLiteral("i"))}, &strErr));
    CHECK_FALSE(setCpkItems(sol, QStringLiteral("S1"), {a, a}, &strErr));
    CHECK_FALSE(setCpkItems(sol, QStringLiteral("S1"), {cpkItem(QString(), QStringLiteral("S1"), QStringLiteral("n"), QStringLiteral("i"))}, &strErr));
    CHECK(cpkItemsOf(sol) == QVector<CpkItem>{a, b});
    // 20261109 ZJH 读不出的条目（新版本的种类）写回时原样留在末尾
    QJsonArray arr = sol.stations[0].extra.value(QLatin1String(kCpkItemsKey)).toArray();
    const QJsonObject oFuture{{QStringLiteral("id"), QStringLiteral("cF")}, {QStringLiteral("kind"), QStringLiteral("hologram")}};
    arr.append(oFuture);
    sol.stations[0].extra.insert(QLatin1String(kCpkItemsKey), arr);
    CHECK(cpkItemsOf(sol).size() == 2);   // 20261109 ZJH 读不出的跳过
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {b}, &strErr));
    const QJsonArray arrAfter = sol.stations[0].extra.value(QLatin1String(kCpkItemsKey)).toArray();
    REQUIRE(arrAfter.size() == 2);
    CHECK(arrAfter.at(1).toObject() == oFuture);
    // 20261109 ZJH 没有读不出的老条目时，删光 = 删键（老方案存一次逐字不变）
    REQUIRE(setCpkItems(sol, QStringLiteral("S2"), {cpkItem(QStringLiteral("cC"), QStringLiteral("S2"), QStringLiteral("n"), QStringLiteral("i"))}, &strErr));
    REQUIRE(setCpkItems(sol, QStringLiteral("S2"), {}, &strErr));
    CHECK_FALSE(sol.stations[1].extra.contains(QLatin1String(kCpkItemsKey)));
    // 20261109 ZJH 没变：不置脏
    sol.clearDirty();
    REQUIRE(setCpkItems(sol, QStringLiteral("S2"), {}, &strErr));
    CHECK_FALSE(sol.isDirty());
    // 20261109 ZJH 规格表：空表删键、变了才置脏
    CpkSpecMap m;
    m.insert(QStringLiteral("cB"), spec(1.0, 2.0));
    setCpkSpecs(sol, m);
    CHECK(sol.isDirty());
    CHECK(cpkSpecsOf(sol) == m);
    sol.clearDirty();
    setCpkSpecs(sol, m);
    CHECK_FALSE(sol.isDirty());
    setCpkSpecs(sol, CpkSpecMap());
    CHECK_FALSE(sol.extra.contains(QLatin1String(kCpkSpecsKey)));
}

TEST_CASE("CPK1 newCpkItemId never reuses an id held by an item or by a spec left behind") {
    Solution sol = twoStations();
    QString strErr;
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("n"), QStringLiteral("i"))}, &strErr));
    CpkSpecMap m;
    m.insert(QStringLiteral("cOld"), spec(1.0, 2.0));
    setCpkSpecs(sol, m);
    QSet<QString> setSeen;
    for (int i = 0; i < 50; ++i) {
        const QString strId = newCpkItemId(sol);
        CHECK(strId.startsWith(QLatin1Char('c')));
        CHECK(strId.size() == 9);
        CHECK(strId != QStringLiteral("cA"));
        CHECK(strId != QStringLiteral("cOld"));
        setSeen.insert(strId);
    }
    CHECK(setSeen.size() == 50);   // 20261109 ZJH 随机串：50 次不撞
}

TEST_CASE("CPK1 recipe layering: compose brings the specs in, the flow file never carries them, save writes them back, a recipe without specs drops them") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFlowDir = flowDirOf(dir.path());
    REQUIRE(QDir().mkpath(strFlowDir));
    // 20261109 ZJH 流程：一个工位一个图像源节点、带一条统计项
    Solution flow;
    flow.strName = QStringLiteral("线体");
    StationDef st;
    st.strName = QStringLiteral("S1");
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    st.flow.nodes << src;
    flow.stations << st;
    QString strErr;
    REQUIRE(setCpkItems(flow, QStringLiteral("S1"), {cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径"))}, &strErr));
    REQUIRE(flow.save(strFlowDir + QStringLiteral("/线体.flow.json"), &strErr));
    // 20261109 ZJH 两份配方：A 填了规格、B 没填
    RecipeDoc recA;
    recA.strName = QStringLiteral("A");
    recA.strFlow = QStringLiteral("线体");
    CpkSpecMap mA;
    mA.insert(QStringLiteral("cA"), spec(9.5, 10.5));
    recA.extra.insert(QLatin1String(kCpkSpecsKey), cpkSpecsToJson(mA));
    recA.extra.insert(QStringLiteral("别的线加的键"), 1);
    const QString strA = dir.path() + QStringLiteral("/A.recipe.json");
    REQUIRE(recA.save(strA, &strErr));
    RecipeDoc recB;
    recB.strName = QStringLiteral("B");
    recB.strFlow = QStringLiteral("线体");
    const QString strB = dir.path() + QStringLiteral("/B.recipe.json");
    REQUIRE(recB.save(strB, &strErr));

    Solution running;
    REQUIRE_MESSAGE(loadSolutionFile(strA, strFlowDir, cpkRegistry(), &running, &strErr), strErr.toStdString());
    CHECK(cpkSpecsOf(running) == mA);                 // 20261109 ZJH 合成带进来
    CHECK(cpkItemsOf(running).size() == 1);           // 20261109 ZJH 统计项随流程
    // 20261109 ZJH 改规格存盘：写回配方、流程文件不带
    CpkSpecMap m2 = mA;
    m2.insert(QStringLiteral("cA"), spec(9.0, 11.0, 1.67));
    setCpkSpecs(running, m2);
    REQUIRE_MESSAGE(saveSolutionFile(running, strA, strFlowDir, &strErr), strErr.toStdString());
    RecipeDoc reread;
    REQUIRE(reread.load(strA, &strErr));
    CHECK(cpkSpecsFromJson(reread.extra.value(QLatin1String(kCpkSpecsKey)).toObject()) == m2);
    CHECK(reread.extra.value(QStringLiteral("别的线加的键")).toInt() == 1);   // 20261109 ZJH 别的未知键照旧
    Solution flowBack;
    REQUIRE(flowBack.load(strFlowDir + QStringLiteral("/线体.flow.json"), &strErr));
    CHECK_FALSE(flowBack.extra.contains(QLatin1String(kCpkSpecsKey)));
    CHECK(cpkItemsOf(flowBack).size() == 1);         // 20261109 ZJH 统计项在流程文件里
    // 20261109 ZJH 装回来还在
    Solution back;
    REQUIRE(loadSolutionFile(strA, strFlowDir, cpkRegistry(), &back, &strErr));
    CHECK(cpkSpecsOf(back) == m2);
    // 20261109 ZJH 同一个方案对象换成没填规格的 B：规格清掉（不冒充）
    Solution b;
    REQUIRE(loadSolutionFile(strB, strFlowDir, cpkRegistry(), &b, &strErr));
    CHECK(cpkSpecsOf(b).isEmpty());
    RecipeDoc docB;
    REQUIRE(docB.load(strB, &strErr));
    Solution recomposed;
    REQUIRE(composeSolution(back, docB, cpkRegistry(), &recomposed, &strErr));
    CHECK(cpkSpecsOf(recomposed).isEmpty());
    // 20261109 ZJH 另存为新配方：照这一份的规格起步；全删了存盘：配方文件里也没有
    const RecipeDoc extracted = extractRecipe(back, QStringLiteral("线体"), QStringLiteral("C"));
    CHECK(cpkSpecsFromJson(extracted.extra.value(QLatin1String(kCpkSpecsKey)).toObject()) == m2);
    setCpkSpecs(back, CpkSpecMap());
    REQUIRE(saveSolutionFile(back, strA, strFlowDir, &strErr));
    REQUIRE(reread.load(strA, &strErr));
    CHECK_FALSE(reread.extra.contains(QLatin1String(kCpkSpecsKey)));
    // 20261109 ZJH 老的整份方案：规格就在它自己的顶层
    Solution whole = twoStations();
    setCpkSpecs(whole, mA);
    const QString strWhole = dir.path() + QStringLiteral("/whole.json");
    REQUIRE(saveSolutionFile(whole, strWhole, strFlowDir, &strErr));
    Solution wholeBack;
    REQUIRE(wholeBack.load(strWhole, &strErr));
    CHECK(cpkSpecsOf(wholeBack) == mA);
}

TEST_CASE("CPK1 undo: a step that only changed CPK items or specs is not structural; undo and redo bring them back exactly") {
    Solution sol = twoStations();
    UndoSession session(sol);
    QVector<bool> vecStructural;   // 20261109 ZJH 每次还原宿主收到的「结构变了没有」
    session.setAfterRestoreFn([&vecStructural](bool bStructural, QString*) {
        vecStructural << bStructural;
        return true;
    });
    QString strErr;
    const QByteArray baEmpty = session.currentSnapshot();
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径"))}, &strErr));
    REQUIRE(session.recordApplied(QStringLiteral("加统计项")));
    const QByteArray baItem = session.currentSnapshot();
    CpkSpecMap m;
    m.insert(QStringLiteral("cA"), spec(9.5, 10.5));
    setCpkSpecs(sol, m);
    REQUIRE(session.recordApplied(QStringLiteral("填规格")));
    const QByteArray baSpec = session.currentSnapshot();
    REQUIRE(session.undo(&strErr));
    CHECK(session.currentSnapshot() == baItem);
    CHECK(cpkSpecsOf(sol).isEmpty());
    REQUIRE(session.undo(&strErr));
    CHECK(session.currentSnapshot() == baEmpty);
    CHECK(cpkItemsOf(sol).isEmpty());
    REQUIRE(session.redo(&strErr));
    REQUIRE(session.redo(&strErr));
    CHECK(session.currentSnapshot() == baSpec);
    CHECK(cpkSpecsOf(sol) == m);
    REQUIRE(vecStructural.size() == 4);
    CHECK(vecStructural == QVector<bool>{false, false, false, false});   // 20261109 ZJH 四次都不重装
}

// ============================================================================
// 抽值
// ============================================================================

TEST_CASE("CPK1 values from the items JSON: node + name must both match, every cavity merged in order, null skipped, seen items collected") {
    const QVector<CpkItem> vecItems{cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径")),
                                    cpkItem(QStringLiteral("cB"), QStringLiteral("S1"), QStringLiteral("卡尺"), QStringLiteral("宽度"))};
    // 20261109 ZJH 一件：找圆·直径 三个穴（第二个量不到 = null）、别的节点同名项、卡尺·宽度、一条没在统计项里的
    const QString strJson = QStringLiteral(
        R"([{"n":"找圆","i":"直径","v":10.1,"k":1,"cv":1,"u":"mm","ok":1},)"
        R"({"n":"找圆","i":"直径","v":null,"k":2,"cv":1,"ok":0},)"
        R"({"n":"找圆","i":"直径","v":10.3,"k":3,"cv":1,"ok":1},)"
        R"({"n":"别的","i":"直径","v":99,"ok":1},)"
        R"({"n":"卡尺","i":"宽度","v":2.5,"ok":1},)"
        R"({"n":"卡尺","i":"高度","v":7,"ok":1}])");
    QVector<CpkSeenItem> vecSeen;
    const QVector<QVector<double>> out = cpkValuesOfItemsJson(strJson, vecItems, &vecSeen);
    REQUIRE(out.size() == 2);
    CHECK(out.at(0) == QVector<double>{10.1, 10.3});
    CHECK(out.at(1) == QVector<double>{2.5});
    REQUIRE(vecSeen.size() == 4);   // 20261109 ZJH 找圆·直径、别的·直径、卡尺·宽度、卡尺·高度（去重、按先后）
    CHECK(vecSeen.at(0).strNode == QStringLiteral("找圆"));
    CHECK(vecSeen.at(0).strUnit == QStringLiteral("mm"));
    CHECK(vecSeen.at(3).strItem == QStringLiteral("高度"));
    CHECK(cpkValuesOfItemsJson(QString(), vecItems) == QVector<QVector<double>>(2));         // 20261109 ZJH 没有检查项
    CHECK(cpkValuesOfItemsJson(QStringLiteral("{bad"), vecItems) == QVector<QVector<double>>(2));   // 20261109 ZJH 坏 JSON
    // 20261109 ZJH 运行时那一路同口径：NaN 跳过、穴位按先后
    const double dNan = std::numeric_limits<double>::quiet_NaN();
    const QVector<abi::CheckItem> vecChecks{chk(QStringLiteral("找圆"), QStringLiteral("直径"), 10.1, 0, true),
                                            chk(QStringLiteral("找圆"), QStringLiteral("直径"), dNan, 1, true),
                                            chk(QStringLiteral("找圆"), QStringLiteral("直径"), 10.3, 2, true),
                                            chk(QStringLiteral("别的"), QStringLiteral("直径"), 99.0),
                                            chk(QStringLiteral("卡尺"), QStringLiteral("宽度"), 2.5)};
    const QVector<QVector<double>> outLive = cpkValuesOfCheckItems(vecChecks, vecItems);
    CHECK(outLive == out);
    // 20261109 ZJH 工具字段类（P2 起另有来处）：检查项那一路不给值
    CpkItem field = vecItems.at(0);
    field.eKind = CpkKind::ToolField;
    CHECK(cpkValuesOfItemsJson(strJson, {field}).at(0).isEmpty());
}

// ============================================================================
// 页签数据层
// ============================================================================

TEST_CASE("CPK1 CpkStore: last-N window, aborted and frameless runs do not count, a spec change recomputes on the spot") {
    Solution sol = twoStations();
    QString strErr;
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径"))}, &strErr));
    CpkStore store(sol);
    CpkRange r;
    r.nLastN = 3;
    store.setRange(r);
    int nChanged = 0;
    QObject::connect(&store, &CpkStore::changed, [&nChanged] { ++nChanged; });
    for (int i = 0; i < 5; ++i) store.onRecord(view(QStringLiteral("S1"), {chk(QStringLiteral("找圆"), QStringLiteral("直径"), 10.0 + i)}));
    store.onRecord(view(QStringLiteral("S1"), {chk(QStringLiteral("找圆"), QStringLiteral("直径"), 50.0)}, true));          // 20261109 ZJH 中止：不算
    store.onRecord(view(QStringLiteral("S1"), {chk(QStringLiteral("找圆"), QStringLiteral("直径"), 60.0)}, false, false));   // 20261109 ZJH 没帧：不算
    store.onRecord(view(QStringLiteral("S2"), {chk(QStringLiteral("找圆"), QStringLiteral("直径"), 70.0)}));                // 20261109 ZJH 别的工位
    CHECK(store.partCount(QStringLiteral("S1")) == 3);
    CHECK(store.valuesOf(QStringLiteral("S1"), QStringLiteral("cA")) == QVector<double>{12.0, 13.0, 14.0});
    REQUIRE(waitIdle(store));
    CHECK(nChanged >= 1);
    // 20261109 ZJH 一件里没有这一项也算一件（最近 N 件按件数）
    store.onRecord(view(QStringLiteral("S1"), {chk(QStringLiteral("卡尺"), QStringLiteral("宽度"), 1.0)}));
    CHECK(store.partCount(QStringLiteral("S1")) == 3);
    CHECK(store.valuesOf(QStringLiteral("S1"), QStringLiteral("cA")) == QVector<double>{13.0, 14.0});
    // 20261109 ZJH 见过的检查项（不论有没有统计项都记）
    CHECK(store.seenItems(QStringLiteral("S2")).size() == 1);
    // 20261109 ZJH 改规格：当场重算（不等合并定时器）
    QVector<CpkRow> rows = store.rows();
    REQUIRE(rows.size() == 1);
    CHECK(rows.at(0).result.eStatus == CpkStatus::NoSpec);
    const int nBefore = nChanged;
    CpkSpecMap m;
    m.insert(QStringLiteral("cA"), spec(0.0, 100.0));
    setCpkSpecs(sol, m);
    store.syncFromSolution();
    CHECK(nChanged == nBefore + 1);
    rows = store.rows();
    CHECK(rows.at(0).result.eStatus == CpkStatus::FewSamples);
    CHECK(rows.at(0).spec == m.value(QStringLiteral("cA")));
    CHECK(rows.at(0).result.n == 2);
    CHECK(store.stationCount() == 1);
    // 20261109 ZJH 改名不重查、不丢数据；删光了工位就不在表里
    CpkItem renamed = cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径"));
    renamed.strName = QStringLiteral("孔径");
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {renamed}, &strErr));
    store.syncFromSolution();
    CHECK(store.valuesOf(QStringLiteral("S1"), QStringLiteral("cA")) == QVector<double>{13.0, 14.0});
    CHECK(store.rows().at(0).item.displayName() == QStringLiteral("孔径"));
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {}, &strErr));
    store.syncFromSolution();
    CHECK(store.rows().isEmpty());
    CHECK(store.stationCount() == 0);
}

TEST_CASE("CPK1 CpkStore: today window drops parts from before local midnight") {
    Solution sol = twoStations();
    QString strErr;
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径"))}, &strErr));
    CpkStore store(sol);
    const qint64 nMidnight = QDateTime(QDate(2026, 11, 9), QTime(0, 0)).toMSecsSinceEpoch();   // 20261109 ZJH 本地零点
    qint64 nNow = nMidnight - 60 * 1000;   // 20261109 ZJH 昨天 23:59
    store.setClockFn([&nNow] { return nNow; });
    CpkRange r;
    r.eKind = CpkRange::Kind::Today;
    store.setRange(r);
    store.onRecord(view(QStringLiteral("S1"), {chk(QStringLiteral("找圆"), QStringLiteral("直径"), 1.0)}));
    store.onRecord(view(QStringLiteral("S1"), {chk(QStringLiteral("找圆"), QStringLiteral("直径"), 2.0)}));
    CHECK(store.partCount(QStringLiteral("S1")) == 2);   // 20261109 ZJH 23:59 那一刻它们是「今天」
    nNow = nMidnight + 60 * 1000;   // 20261109 ZJH 过了零点
    store.onRecord(view(QStringLiteral("S1"), {chk(QStringLiteral("找圆"), QStringLiteral("直径"), 3.0)}));
    CHECK(store.partCount(QStringLiteral("S1")) == 1);
    CHECK(store.valuesOf(QStringLiteral("S1"), QStringLiteral("cA")) == QVector<double>{3.0});
    REQUIRE(waitIdle(store));
}

TEST_CASE("CPK1 CpkStore backfill: the fetch runs off the UI thread with the range, parts that arrive meanwhile are appended after the database ones") {
    Solution sol = twoStations();
    QString strErr;
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径"))}, &strErr));
    CpkStore store(sol);
    qint64 nNow = 1'000'000;
    store.setClockFn([&nNow] { return nNow; });
    std::atomic_bool bRelease{false};           // 20261109 ZJH 放行读库（先让途中件进来）
    std::atomic_int nCalls{0};                  // 20261109 ZJH 读库次数
    std::atomic_bool bOffUi{true};              // 20261109 ZJH 读库都不在界面线程
    CpkFetchRequest lastReq;                    // 20261109 ZJH 最后一次请求（读库线程写、界面线程等 idle 之后读）
    QThread* pUi = QThread::currentThread();
    store.setFetchFn([&](const CpkFetchRequest& req, const std::atomic_bool& bCancel) {
        ++nCalls;
        if (QThread::currentThread() == pUi) bOffUi = false;
        lastReq = req;
        while (!bRelease.load() && !bCancel.load()) QThread::msleep(2);
        CpkFetchResult res;
        res.bOk = true;
        for (int i = 0; i < 3; ++i) {   // 20261109 ZJH 库里三件（时间升序）
            CpkPart p;
            p.nTsMs = 100 + i;
            p.vecValues = {QVector<double>{1.0 + i}};
            res.vecParts << p;
        }
        res.vecSeen << CpkSeenItem{QStringLiteral("库里"), QStringLiteral("见过"), QString()};
        return res;
    });
    CHECK(store.loading());
    store.onRecord(view(QStringLiteral("S1"), {chk(QStringLiteral("找圆"), QStringLiteral("直径"), 9.0)}));   // 20261109 ZJH 回填途中来的一件
    bRelease = true;
    REQUIRE(waitIdle(store));
    CHECK(nCalls.load() == 1);
    CHECK(bOffUi.load());
    CHECK(lastReq.strStation == QStringLiteral("S1"));
    CHECK(lastReq.nLastN == kCpkDefaultLastN);
    CHECK(lastReq.nFromMs == 0);
    CHECK(lastReq.nToMs == 1'000'000);   // 20261109 ZJH 只读到发请求那一刻
    CHECK(lastReq.nMaxRows == kCpkMaxRows);
    CHECK(store.valuesOf(QStringLiteral("S1"), QStringLiteral("cA")) == QVector<double>{1.0, 2.0, 3.0, 9.0});   // 20261109 ZJH 库里的在前、途中件接后
    CHECK(store.seenItems(QStringLiteral("S1")).size() == 2);   // 20261109 ZJH 库里见过的 + 途中件里的
    // 20261109 ZJH 换成「今天」：按零点重查
    CpkRange r;
    r.eKind = CpkRange::Kind::Today;
    store.setRange(r);
    REQUIRE(waitIdle(store));
    CHECK(nCalls.load() == 2);
    CHECK(lastReq.nLastN == 0);
    CHECK(lastReq.nFromMs == QDateTime::fromMSecsSinceEpoch(1'000'000).date().startOfDay().toMSecsSinceEpoch());
    // 20261109 ZJH 只改规格不重查；加一条新取值的统计项才重查
    CpkSpecMap m;
    m.insert(QStringLiteral("cA"), spec(0.0, 5.0));
    setCpkSpecs(sol, m);
    store.syncFromSolution();
    REQUIRE(waitIdle(store));
    CHECK(nCalls.load() == 2);
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径")),
                                                    cpkItem(QStringLiteral("cB"), QStringLiteral("S1"), QStringLiteral("卡尺"), QStringLiteral("宽度"))}, &strErr));
    store.syncFromSolution();
    REQUIRE(waitIdle(store));
    CHECK(nCalls.load() == 3);
    CHECK(lastReq.vecItems.size() == 2);
    // 20261109 ZJH 读库出错：说原因
    store.setFetchFn([](const CpkFetchRequest&, const std::atomic_bool&) {
        CpkFetchResult res;
        res.strError = QStringLiteral("盘掉了");
        return res;
    });
    REQUIRE(waitIdle(store));
    CHECK(store.lastError() == QStringLiteral("盘掉了"));
}

// ============================================================================
// 20261109 ZJH CPK 统计 P2：三类取值、随件落盘的数、方案回调、页签数据层（对位 / 工具字段、交界不丢不重）
// ============================================================================

namespace {
// 20261109 ZJH 一条别的种类的统计项
CpkItem kindItem(const QString& strId, CpkKind eKind, const QString& strNode, const QString& strKey) {
    CpkItem it = cpkItem(strId, QStringLiteral("S1"), strNode, strKey);   // 20261109 ZJH 先按检查项造
    it.eKind = eKind;                                                      // 20261109 ZJH 换种类
    return it;
}
// 20261109 ZJH 带墙钟与运行序号的一件（认得出是哪一件）
RecordView keyedView(const QString& strStation, qint64 nWallMs, quint64 nSeq, const QVector<abi::CheckItem>& vecItems, const QMap<QString, double>& mapVals = {}) {
    RecordView v = view(strStation, vecItems);   // 20261109 ZJH 先按 P1 造
    v.nWallMs = nWallMs;                         // 20261109 ZJH 墙钟
    v.nRunSeq = nSeq;                            // 20261109 ZJH 运行序号
    v.mapVals = mapVals;                         // 20261109 ZJH 随件落盘的数
    return v;
}
}   // namespace

TEST_CASE("CPK2 three kinds: check items come from items, tool fields by node.field and assembly keys by key from vals; null / NaN skipped; a check item never takes a vals value") {
    const QVector<CpkItem> vecItems{cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("卡尺"), QStringLiteral("width")),   // 20261109 ZJH 检查项（同名）
                                    kindItem(QStringLiteral("cF"), CpkKind::ToolField, QStringLiteral("卡尺"), QStringLiteral("width")),
                                    kindItem(QStringLiteral("cX"), CpkKind::Assembly, QString(), QStringLiteral("asm.dx")),
                                    kindItem(QStringLiteral("cR"), CpkKind::Assembly, QString(), QStringLiteral("asm.res.x"))};
    // 20261109 ZJH items：检查项本身 + 两条名字恰好像 vals 键的检查项（只能喂检查项类：工具字段 / 对位类不认 items）
    const QString strItems = QStringLiteral(R"([{"n":"卡尺","i":"width","v":1.5,"ok":1},{"n":"卡尺","i":"卡尺.width","v":8,"ok":1},{"n":"别处","i":"asm.dx","v":7,"ok":1}])");
    // 20261109 ZJH vals：工具字段键、对位键、一个 null、一个只叫 width 的键（不是 节点.字段：谁都不认）
    const QString strVals = QStringLiteral(R"({"卡尺.width":2.5,"asm.dx":0.01,"asm.res.x":null,"width":9})");
    QVector<CpkSeenItem> vecSeen;
    const QVector<QVector<double>> out = cpkValuesOfRow(strItems, strVals, vecItems, &vecSeen);
    REQUIRE(out.size() == 4);
    CHECK(out.at(0) == QVector<double>{1.5});    // 20261109 ZJH 检查项只从 items 来
    CHECK(out.at(1) == QVector<double>{2.5});    // 20261109 ZJH 工具字段按 节点.字段
    CHECK(out.at(2) == QVector<double>{0.01});   // 20261109 ZJH 对位键按键
    CHECK(out.at(3).isEmpty());                  // 20261109 ZJH null 跳过
    REQUIRE(vecSeen.size() == 3);                // 20261109 ZJH 只记检查项（items 里的三条）
    CHECK(vecSeen.at(0).eKind == CpkKind::CheckItem);
    // 20261109 ZJH 运行时那一路同口径（NaN 跳过；检查项里像 vals 键的名字同样不喂另两类）
    const QMap<QString, double> mapVals{{QStringLiteral("卡尺.width"), 2.5}, {QStringLiteral("asm.dx"), 0.01},
                                        {QStringLiteral("asm.res.x"), std::numeric_limits<double>::quiet_NaN()}, {QStringLiteral("width"), 9.0}};
    CHECK(cpkValuesOfRecord({chk(QStringLiteral("卡尺"), QStringLiteral("width"), 1.5), chk(QStringLiteral("卡尺"), QStringLiteral("卡尺.width"), 8.0),
                             chk(QStringLiteral("别处"), QStringLiteral("asm.dx"), 7.0)}, mapVals, vecItems) == out);
    CHECK(cpkValuesOfVals(mapVals, vecItems).at(0).isEmpty());   // 20261109 ZJH 检查项不吃 vals
    // 20261109 ZJH 坏的 / 不是对象的 vals：全空，不崩
    CHECK(cpkValuesOfValsJson(QStringLiteral("{bad"), vecItems) == QVector<QVector<double>>(4));
    CHECK(cpkValuesOfValsJson(QStringLiteral("[1,2]"), vecItems) == QVector<QVector<double>>(4));
    CHECK(cpkValuesOfValsJson(QString(), vecItems) == QVector<QVector<double>>(4));
}

TEST_CASE("CPK2 item JSON and keys: since round-trips, assembly items show the key's display name and unit, field specs come from tool-field items only and once per key") {
    CpkItem f = kindItem(QStringLiteral("c1"), CpkKind::ToolField, QStringLiteral("卡尺"), QStringLiteral("width"));
    f.nSinceMs = 1762650000123LL;
    const QJsonObject o = f.toJson();
    CHECK(o.value(QStringLiteral("since")).toDouble() == 1762650000123.0);   // 20261109 ZJH 按数写
    CpkItem back;
    REQUIRE(CpkItem::fromJson(o, &back));
    back.strStation = f.strStation;
    CHECK(back == f);
    CHECK(back.nSinceMs == 1762650000123LL);
    CHECK_FALSE(cpkItem(QStringLiteral("c2"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径")).toJson().contains(QStringLiteral("since")));   // 20261109 ZJH P1 的条目逐字不变
    // 20261109 ZJH 对位键：九个、按显示先后；显示名与单位
    CHECK(cpkAsmKeys() == QStringList{QStringLiteral("asm.dx"), QStringLiteral("asm.dy"), QStringLiteral("asm.dtheta"), QStringLiteral("asm.rck.dx"), QStringLiteral("asm.rck.dy"),
                                      QStringLiteral("asm.rck.dd"), QStringLiteral("asm.res.x"), QStringLiteral("asm.res.y"), QStringLiteral("asm.res.theta")});
    const CpkItem a = kindItem(QStringLiteral("c3"), CpkKind::Assembly, QString(), QStringLiteral("asm.dx"));
    CHECK(a.displayName() == QStringLiteral("对位 · 产品偏差 ΔX"));
    CHECK(cpkAsmKeyUnit(QStringLiteral("asm.dtheta")) == QStringLiteral("°"));
    CHECK(cpkAsmKeyUnit(QStringLiteral("asm.res.y")) == QStringLiteral("mm"));
    CHECK(cpkAsmKeyName(QStringLiteral("asm.future")) == QStringLiteral("asm.future"));   // 20261109 ZJH 认不出：原样
    CHECK(cpkFieldValueKey(QStringLiteral("卡尺"), QStringLiteral("width")) == QStringLiteral("卡尺.width"));
    // 20261109 ZJH 选中组：只要工具字段、同一个键一条、坏条目跳过
    CpkItem f2 = f;
    f2.strId = QStringLiteral("c4");
    CpkItem bad = kindItem(QStringLiteral("c5"), CpkKind::ToolField, QString(), QStringLiteral("x"));
    // 20261109 ZJH 变异 F7 存活后补：检查项用别的节点 / 项名（与工具字段同名时去重会把它盖住，看不出检查项混进来了）
    const RecordValueSpecs specs = cpkFieldValueSpecs(QVector<CpkItem>{cpkItem(QStringLiteral("c6"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径")), f, f2, a, bad});
    REQUIRE(specs.size() == 1);
    CHECK(specs.at(0) == RecordValueSpec{QStringLiteral("卡尺.width"), QStringLiteral("卡尺"), QStringLiteral("width"), false});
}

TEST_CASE("CPK2 solution callback: setCpkItems and an undo step that changes items notify with the solution and the station; unchanged writes and specs do not; replaceContent keeps it") {
    Solution sol = twoStations();
    QStringList lstStations;            // 20261109 ZJH 收到通知的工位
    const Solution* pLast = nullptr;    // 20261109 ZJH 最后一次通知带的方案
    sol.setCpkItemsChanged([&lstStations, &pLast](const Solution& s, const QString& strStation) {
        lstStations << strStation;
        pLast = &s;
    });
    QString strErr;
    const CpkItem it = kindItem(QStringLiteral("cF"), CpkKind::ToolField, QStringLiteral("卡尺"), QStringLiteral("width"));
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {it}, &strErr));
    CHECK(lstStations == QStringList{QStringLiteral("S1")});
    CHECK(pLast == &sol);
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {it}, &strErr));   // 20261109 ZJH 没变：不通知
    CpkSpecMap m;
    m.insert(QStringLiteral("cF"), spec(1.0, 3.0));
    setCpkSpecs(sol, m);                                              // 20261109 ZJH 规格不是统计项：不通知
    CHECK(lstStations.size() == 1);
    // 20261109 ZJH 副本上改：通知带的是副本（接收方据此认出不是自己绑的那一份）
    Solution copy = sol;
    REQUIRE(setCpkItems(copy, QStringLiteral("S2"), {kindItem(QStringLiteral("cG"), CpkKind::ToolField, QStringLiteral("卡尺"), QStringLiteral("h"))}, &strErr));
    CHECK(lstStations.size() == 2);
    CHECK(pLast == &copy);
    // 20261109 ZJH 撤 / 重做只差统计项的一步：applyCpkStep 换回 S1 的统计项并通知 S1（S2 没变不通知）
    const Solution from = sol;
    Solution to = sol;
    REQUIRE(setCpkItems(to, QStringLiteral("S1"), {}, &strErr));
    lstStations.clear();
    applyCpkStep(sol, from, to);
    CHECK(lstStations == QStringList{QStringLiteral("S1")});
    CHECK(pLast == &sol);
    CHECK(cpkItemsOf(sol).isEmpty());
    // 20261109 ZJH 换内容（换型 / 回滚）保留回调
    sol.replaceContent(twoStations());
    lstStations.clear();
    REQUIRE(setCpkItems(sol, QStringLiteral("S2"), {it}, &strErr));
    CHECK(lstStations == QStringList{QStringLiteral("S2")});
}

TEST_CASE("CPK2 captureRecordValues: a missing key or a list writes nothing, a single number is written, a non-number is NaN, only-if-OK specs need an OK part") {
    abi::ResultTable table;
    table.setScalar(QStringLiteral("复检"), QStringLiteral("dX"), {0.004});
    table.setScalar(QStringLiteral("卡尺"), QStringLiteral("width"), {qlonglong(64)});
    table.setScalar(QStringLiteral("卡尺"), QStringLiteral("name"), {QStringLiteral("abc")});
    table.setScalar(QStringLiteral("卡尺"), QStringLiteral("widths"), {1.0, 2.0});
    const RecordValueSpecs specs{{QStringLiteral("asm.rck.dx"), QStringLiteral("复检"), QStringLiteral("dX"), false},
                                 {QStringLiteral("asm.res.x"), QStringLiteral("复检"), QStringLiteral("dX"), true},
                                 {QStringLiteral("卡尺.width"), QStringLiteral("卡尺"), QStringLiteral("width"), false},
                                 {QStringLiteral("卡尺.name"), QStringLiteral("卡尺"), QStringLiteral("name"), false},
                                 {QStringLiteral("卡尺.widths"), QStringLiteral("卡尺"), QStringLiteral("widths"), false},
                                 {QStringLiteral("判定.dX"), QStringLiteral("超限与精度判定"), QStringLiteral("dX"), false},
                                 {QString(), QStringLiteral("卡尺"), QStringLiteral("width"), false}};
    const QMap<QString, double> mapOk = captureRecordValues(specs, table, true);
    CHECK(mapOk.value(QStringLiteral("asm.rck.dx")) == 0.004);
    CHECK(mapOk.value(QStringLiteral("asm.res.x")) == 0.004);        // 20261109 ZJH 判 OK：贴合残差也有
    CHECK(mapOk.value(QStringLiteral("卡尺.width")) == 64.0);
    REQUIRE(mapOk.contains(QStringLiteral("卡尺.name")));
    CHECK(std::isnan(mapOk.value(QStringLiteral("卡尺.name"))));      // 20261109 ZJH 不是数：NaN（库里 null）
    CHECK_FALSE(mapOk.contains(QStringLiteral("卡尺.widths")));       // 20261109 ZJH 多值：不写
    CHECK_FALSE(mapOk.contains(QStringLiteral("判定.dX")));           // 20261109 ZJH 节点没跑（结果表里没有）：不写
    CHECK(mapOk.size() == 4);                                         // 20261109 ZJH 没有键的坏条目也不写
    const QMap<QString, double> mapNg = captureRecordValues(specs, table, false);
    CHECK(mapNg.contains(QStringLiteral("asm.rck.dx")));              // 20261109 ZJH NG 件：复检偏差照记
    CHECK_FALSE(mapNg.contains(QStringLiteral("asm.res.x")));         // 20261109 ZJH 贴合残差只要 OK 件
}

TEST_CASE("CPK2 CpkStore: tool-field and assembly items take their values from the part's vals; the part's own wall clock is its time (today window)") {
    Solution sol = twoStations();
    QString strErr;
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {kindItem(QStringLiteral("cF"), CpkKind::ToolField, QStringLiteral("卡尺"), QStringLiteral("width")),
                                                    kindItem(QStringLiteral("cX"), CpkKind::Assembly, QString(), QStringLiteral("asm.dx"))}, &strErr));
    CpkStore store(sol);
    const qint64 nMidnight = QDateTime(QDate(2026, 11, 9), QTime(0, 0)).toMSecsSinceEpoch();   // 20261109 ZJH 本地零点
    qint64 nNow = nMidnight + 60 * 1000;     // 20261109 ZJH 00:01（store 的钟）
    store.setClockFn([&nNow] { return nNow; });
    CpkRange r;
    r.eKind = CpkRange::Kind::Today;
    store.setRange(r);
    // 20261109 ZJH 一件昨天 23:59 发布、此刻才到（墙钟在零点前）：不算今天
    store.onRecord(keyedView(QStringLiteral("S1"), nMidnight - 60 * 1000, 1, {}, {{QStringLiteral("卡尺.width"), 99.0}, {QStringLiteral("asm.dx"), 9.0}}));
    CHECK(store.partCount(QStringLiteral("S1")) == 0);
    for (int i = 0; i < 5; ++i) {   // 20261109 ZJH 今天五件
        store.onRecord(keyedView(QStringLiteral("S1"), nMidnight + 1000 * (i + 1), static_cast<quint64>(10 + i), {},
                                 {{QStringLiteral("卡尺.width"), 2.0 + i}, {QStringLiteral("asm.dx"), 0.01 * i}}));
    }
    CHECK(store.partCount(QStringLiteral("S1")) == 5);
    CHECK(store.valuesOf(QStringLiteral("S1"), QStringLiteral("cF")) == QVector<double>{2.0, 3.0, 4.0, 5.0, 6.0});
    QVector<double> vecDx;   // 20261109 ZJH 喂进去的对位键（同一个算式，逐位相等）
    for (int i = 0; i < 5; ++i) vecDx << 0.01 * i;
    CHECK(store.valuesOf(QStringLiteral("S1"), QStringLiteral("cX")) == vecDx);
    const QVector<CpkRow> rows = store.rows();
    REQUIRE(rows.size() == 2);
    CHECK(rows.at(1).item.displayName() == QStringLiteral("对位 · 产品偏差 ΔX"));
    CHECK(rows.at(1).result.n == 5);
    REQUIRE(waitIdle(store));
}

TEST_CASE("CPK2 CpkStore backfill boundary: parts in the window that the database does not have yet are kept, parts it already has are not counted twice, a late duplicate is dropped, a reload keeps the window") {
    Solution sol = twoStations();
    QString strErr;
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径"))}, &strErr));
    CpkStore store(sol);
    qint64 nNow = 1'000'000;
    store.setClockFn([&nNow] { return nNow; });
    const auto part = [](quint64 nSeq, double d) {   // 20261109 ZJH 第 nSeq 件：墙钟 1000 × nSeq、直径 d
        return keyedView(QStringLiteral("S1"), 1000LL * static_cast<qint64>(nSeq), nSeq, {chk(QStringLiteral("找圆"), QStringLiteral("直径"), d)});
    };
    // 20261109 ZJH 读库之前来了四件（第 1–4 件）
    for (quint64 k = 1; k <= 4; ++k) store.onRecord(part(k, static_cast<double>(k)));
    REQUIRE(store.partCount(QStringLiteral("S1")) == 4);
    // 20261109 ZJH 库里：更早的第 0 件 + 已落盘的第 1–3 件 + 第 5 件（读库那一刻它已落盘）；第 4 件还在写库队列里没落盘
    std::atomic_bool bRelease{false};
    std::atomic_int nCalls{0};   // 20261109 ZJH 读库次数（重查真的发生了）
    QVector<quint64> vecDb{0, 1, 2, 3, 5};
    const auto fnDb = [&vecDb, &bRelease, &nCalls](const CpkFetchRequest&, const std::atomic_bool& bCancel) {
        ++nCalls;
        while (!bRelease.load() && !bCancel.load()) QThread::msleep(2);
        CpkFetchResult res;
        res.bOk = true;
        for (quint64 k : vecDb) {
            CpkPart p;
            p.nTsMs = k == 0 ? 500 : 1000LL * static_cast<qint64>(k);
            p.nRunSeq = k;
            p.vecValues = {QVector<double>{k == 0 ? 0.5 : static_cast<double>(k)}};
            res.vecParts << p;
        }
        return res;
    };
    store.setFetchFn(fnDb);
    CHECK(store.loading());
    store.onRecord(part(5, 5.0));   // 20261109 ZJH 回填途中第 5 件也到了（库里已有它）
    bRelease = true;
    REQUIRE(waitIdle(store));
    // 20261109 ZJH 不丢（第 4 件还在）、不重（第 5 件只一次）、按时刻排
    CHECK(store.valuesOf(QStringLiteral("S1"), QStringLiteral("cA")) == QVector<double>{0.5, 1.0, 2.0, 3.0, 4.0, 5.0});
    CHECK(store.partRunSeqs(QStringLiteral("S1")) == QVector<quint64>{0, 1, 2, 3, 4, 5});
    // 20261109 ZJH 晚到的重复件（库里先读到了第 3 件，来件这才到）：不再加；新的第 6 件照加
    store.onRecord(part(3, 3.0));
    CHECK(store.partCount(QStringLiteral("S1")) == 6);
    store.onRecord(part(6, 6.0));
    CHECK(store.partCount(QStringLiteral("S1")) == 7);
    // 20261109 ZJH 换方案 / 配方重查：窗口不清空——库里此刻有 0–5，第 6 件还没落盘：合并后 0–6 一件不少、不重
    vecDb = {0, 1, 2, 3, 4, 5};
    const int nCallsBefore = nCalls.load();
    store.reload();
    REQUIRE(waitIdle(store));
    CHECK(nCalls.load() == nCallsBefore + 1);   // 20261109 ZJH 重查了一次（统计项没变也查）
    CHECK(store.partRunSeqs(QStringLiteral("S1")) == QVector<quint64>{0, 1, 2, 3, 4, 5, 6});
    CHECK(store.valuesOf(QStringLiteral("S1"), QStringLiteral("cA")) == QVector<double>{0.5, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0});
    // 20261109 ZJH 最近 N 件照旧按件数删（合并之后再删）
    CpkRange r;
    r.nLastN = 3;
    store.setRange(r);
    REQUIRE(waitIdle(store));
    CHECK(store.partRunSeqs(QStringLiteral("S1")) == QVector<quint64>{4, 5, 6});
}

// ============================================================================
// 20261109 ZJH CPK 统计 P3：班次、统计页的查询、直方图、只差 CPK 的撤销步、页签「本班」
// ============================================================================

namespace {
// 20261109 ZJH 本地时刻 → 墙钟毫秒（班次按本地钟认）
qint64 at(int nY, int nM, int nD, int nH, int nMin, int nS = 0) { return QDateTime(QDate(nY, nM, nD), QTime(nH, nMin, nS)).toMSecsSinceEpoch(); }
// 20261109 ZJH 一班（名字、起止的时:分）
CpkShift shift(const QString& strName, int nStartH, int nStartM, int nEndH, int nEndM) { return CpkShift{strName, nStartH * 60 + nStartM, nEndH * 60 + nEndM}; }
// 20261109 ZJH 一件：只有时刻（班次筛只看时刻）
CpkPart partAt(qint64 nTs, double dValue = 1.0) {
    CpkPart p;
    p.nTsMs = nTs;
    p.vecValues = {QVector<double>{dValue}};
    return p;
}
}   // namespace

TEST_CASE("CPK3 shifts: the default is day 08:00-20:00 and night 20:00-08:00; validity refuses none, more than three, blank or duplicate names, start == end, out of range and overlaps (also across midnight) but allows gaps") {
    const CpkShiftTable def = cpkDefaultShifts();
    REQUIRE(def.size() == 2);
    CHECK(def[0].nStartMin == 8 * 60);
    CHECK(def[0].nEndMin == 20 * 60);
    CHECK_FALSE(def[0].crossesMidnight());
    CHECK(def[1].nStartMin == 20 * 60);
    CHECK(def[1].nEndMin == 8 * 60);
    CHECK(def[1].crossesMidnight());
    QString strWhy;
    CHECK(cpkShiftsValid(def, &strWhy));
    CHECK_FALSE(cpkShiftsValid({}, &strWhy));
    CHECK_FALSE(strWhy.isEmpty());
    CHECK_FALSE(cpkShiftsValid({shift(QStringLiteral("A"), 0, 0, 6, 0), shift(QStringLiteral("B"), 6, 0, 12, 0), shift(QStringLiteral("C"), 12, 0, 18, 0),
                                shift(QStringLiteral("D"), 18, 0, 0, 0)}, &strWhy));   // 20261109 ZJH 四班
    CHECK_FALSE(cpkShiftsValid({shift(QString(), 8, 0, 20, 0)}, &strWhy));             // 20261109 ZJH 没名字
    CHECK_FALSE(cpkShiftsValid({shift(QStringLiteral("A"), 0, 0, 8, 0), shift(QStringLiteral("A"), 8, 0, 16, 0)}, &strWhy));   // 20261109 ZJH 重名
    CHECK_FALSE(cpkShiftsValid({shift(QStringLiteral("甲"), 8, 0, 8, 0)}, &strWhy));   // 20261109 ZJH 起 = 止
    CHECK(strWhy.contains(QStringLiteral("甲")));
    // 20261109 ZJH 越界：先看止 = 1440（判据坏了也不越界取下标），钉住了再看起 = −1（判据坏了会拿 −1 当下标，所以用 REQUIRE 挡在前面）
    REQUIRE_FALSE(cpkShiftsValid({CpkShift{QStringLiteral("A"), 0, kCpkMinutesPerDay}}, &strWhy));
    CHECK_FALSE(cpkShiftsValid({CpkShift{QStringLiteral("A"), -1, 480}}, &strWhy));
    // 20261109 ZJH 重叠：白班到 20:00、夜班 19:00 起
    CHECK_FALSE(cpkShiftsValid({shift(QStringLiteral("白班"), 8, 0, 20, 0), shift(QStringLiteral("夜班"), 19, 0, 8, 0)}, &strWhy));
    CHECK((strWhy.contains(QStringLiteral("白班")) && strWhy.contains(QStringLiteral("夜班"))));
    // 20261109 ZJH 跨零点的那一班次日早上那一段压到白班：夜班到 09:00
    CHECK_FALSE(cpkShiftsValid({shift(QStringLiteral("白班"), 8, 0, 20, 0), shift(QStringLiteral("夜班"), 20, 0, 9, 0)}, &strWhy));
    CHECK(cpkShiftsValid({shift(QStringLiteral("早"), 6, 0, 14, 0), shift(QStringLiteral("中"), 14, 0, 22, 0)}, &strWhy));   // 20261109 ZJH 22:00–06:00 空档：合法
    CHECK(cpkShiftsValid({shift(QStringLiteral("早"), 0, 0, 8, 0), shift(QStringLiteral("中"), 8, 0, 16, 0), shift(QStringLiteral("晚"), 16, 0, 0, 0)}, &strWhy));   // 20261109 ZJH 三班，末班到零点
}

TEST_CASE("CPK3 shifts JSON: round trip with HH:mm times; empty means the defaults (ok); broken JSON, a bad time or an invalid table falls back to the defaults (not ok); texts") {
    const CpkShiftTable three{shift(QStringLiteral("早"), 6, 0, 14, 0), shift(QStringLiteral("中"), 14, 0, 22, 0), shift(QStringLiteral("夜"), 22, 0, 6, 0)};
    const QString strJson = cpkShiftsToJson(three);
    CHECK(strJson.contains(QStringLiteral("\"06:00\"")));
    CHECK(strJson.contains(QStringLiteral("\"22:00\"")));
    bool bOk = false;
    CHECK(cpkShiftsFromJson(strJson, &bOk) == three);
    CHECK(bOk);
    CHECK(cpkShiftsFromJson(QString(), &bOk) == cpkDefaultShifts());
    CHECK(bOk);   // 20261109 ZJH 没设过不算坏
    CHECK(cpkShiftsFromJson(QStringLiteral("not json"), &bOk) == cpkDefaultShifts());
    CHECK_FALSE(bOk);
    CHECK(cpkShiftsFromJson(QStringLiteral("[{\"name\":\"A\",\"start\":\"8点\",\"end\":\"20:00\"}]"), &bOk) == cpkDefaultShifts());
    CHECK_FALSE(bOk);
    CHECK(cpkShiftsFromJson(QStringLiteral("[{\"name\":\"A\",\"start\":\"08:00\",\"end\":\"08:00\"}]"), &bOk) == cpkDefaultShifts());
    CHECK_FALSE(bOk);
    CHECK(cpkMinuteText(0) == QStringLiteral("00:00"));
    CHECK(cpkMinuteText(23 * 60 + 59) == QStringLiteral("23:59"));
    CHECK(cpkShiftText(three[2]) == QStringLiteral("夜 22:00–06:00"));
    CHECK(cpkShiftsText(three).contains(QStringLiteral("中 14:00–22:00")));
}

TEST_CASE("CPK3 shift of a moment: start is in, end is out; the night shift's half after midnight belongs to the previous shift day (also across month and year); a gap is no shift; three shifts") {
    const CpkShiftTable def = cpkDefaultShifts();
    QDate day;
    CHECK(cpkShiftAt(def, at(2026, 11, 9, 8, 0), &day) == 0);
    CHECK(day == QDate(2026, 11, 9));
    CHECK(cpkShiftAt(def, at(2026, 11, 9, 19, 59, 59), &day) == 0);
    CHECK(cpkShiftAt(def, at(2026, 11, 9, 20, 0), &day) == 1);
    CHECK(day == QDate(2026, 11, 9));
    CHECK(cpkShiftAt(def, at(2026, 11, 9, 23, 59), &day) == 1);
    CHECK(day == QDate(2026, 11, 9));
    CHECK(cpkShiftAt(def, at(2026, 11, 10, 0, 0), &day) == 1);   // 20261109 ZJH 过了零点：仍是 11-09 开的夜班
    CHECK(day == QDate(2026, 11, 9));
    CHECK(cpkShiftAt(def, at(2026, 11, 10, 7, 59, 59), &day) == 1);
    CHECK(day == QDate(2026, 11, 9));
    CHECK(cpkShiftAt(def, at(2026, 11, 10, 8, 0), &day) == 0);
    CHECK(day == QDate(2026, 11, 10));
    CHECK(cpkShiftAt(def, at(2027, 1, 1, 3, 0), &day) == 1);     // 20261109 ZJH 跨年：前一年最后一天的夜班
    CHECK(day == QDate(2026, 12, 31));
    CHECK(cpkShiftAt(def, at(2026, 12, 1, 7, 0), &day) == 1);    // 20261109 ZJH 跨月
    CHECK(day == QDate(2026, 11, 30));
    const CpkShiftTable gap{shift(QStringLiteral("早"), 6, 0, 14, 0), shift(QStringLiteral("中"), 14, 0, 22, 0)};
    CHECK(cpkShiftAt(gap, at(2026, 11, 9, 23, 0), &day) == -1);
    CHECK(cpkShiftAt(gap, at(2026, 11, 9, 5, 59), &day) == -1);
    CHECK(cpkShiftAt(gap, at(2026, 11, 9, 22, 0), &day) == -1);   // 20261109 ZJH 止不含
    CHECK(cpkShiftAt(gap, at(2026, 11, 9, 21, 59), &day) == 1);
    const CpkShiftTable three{shift(QStringLiteral("早"), 0, 0, 8, 0), shift(QStringLiteral("中"), 8, 0, 16, 0), shift(QStringLiteral("晚"), 16, 0, 0, 0)};
    CHECK(cpkShiftAt(three, at(2026, 11, 9, 23, 59), &day) == 2);
    CHECK(day == QDate(2026, 11, 9));
    CHECK(cpkShiftAt(three, at(2026, 11, 10, 0, 0), &day) == 0);
    CHECK(day == QDate(2026, 11, 10));
    CHECK(cpkShiftAt(three, at(2026, 11, 10, 8, 0), &day) == 1);
}

TEST_CASE("CPK3 shift spans: a day shift lies in its day, a night shift ends the next morning, a shift ending at 00:00 ends at the next midnight; the current shift of a moment; outside every shift is an empty span") {
    const CpkShiftTable def = cpkDefaultShifts();
    REQUIRE(def.size() == 2);   // 20261109 ZJH 先钉住两班再取下标（越界取下标在 Debug 下弹断言框、进程挂住）
    CpkSpan sp = cpkShiftSpan(def[0], QDate(2026, 11, 9));
    CHECK(sp.nFromMs == at(2026, 11, 9, 8, 0));
    CHECK(sp.nToMs == at(2026, 11, 9, 20, 0));
    sp = cpkShiftSpan(def[1], QDate(2026, 11, 9));
    CHECK(sp.nFromMs == at(2026, 11, 9, 20, 0));
    CHECK(sp.nToMs == at(2026, 11, 10, 8, 0));
    CHECK(sp.contains(at(2026, 11, 10, 7, 59)));
    CHECK_FALSE(sp.contains(at(2026, 11, 10, 8, 0)));
    sp = cpkShiftSpan(shift(QStringLiteral("晚"), 16, 0, 0, 0), QDate(2026, 12, 31));
    CHECK(sp.nToMs == at(2027, 1, 1, 0, 0));
    int nShift = -2;
    sp = cpkCurrentShift(def, at(2026, 11, 10, 3, 0), &nShift);
    CHECK(nShift == 1);
    CHECK(sp.nFromMs == at(2026, 11, 9, 20, 0));
    CHECK(sp.nToMs == at(2026, 11, 10, 8, 0));
    sp = cpkCurrentShift(def, at(2026, 11, 10, 12, 0), &nShift);
    CHECK(nShift == 0);
    CHECK(sp.nFromMs == at(2026, 11, 10, 8, 0));
    const CpkShiftTable gap{shift(QStringLiteral("早"), 6, 0, 14, 0), shift(QStringLiteral("中"), 14, 0, 22, 0)};
    sp = cpkCurrentShift(gap, at(2026, 11, 9, 23, 0), &nShift);
    CHECK(nShift == -1);
    CHECK(sp.isEmpty());
}

TEST_CASE("CPK3 stats query: each period becomes the right inclusive time range with recipe and station; this shift filters by the current shift; a picked shift filters; invalid filters say why") {
    const CpkShiftTable def = cpkDefaultShifts();
    const qint64 nNow = at(2026, 11, 10, 3, 30);   // 20261109 ZJH 11-09 开的夜班里
    CpkStatsFilter f;
    f.strStation = QStringLiteral("S1");
    f.strRecipe = QStringLiteral("配方甲");
    f.ePeriod = CpkPeriod::Today;
    CpkStatsQuery q = cpkStatsQueryOf(f, def, nNow);
    REQUIRE(q.bValid);
    CHECK(q.req.strStation == QStringLiteral("S1"));
    CHECK(q.req.strRecipe == QStringLiteral("配方甲"));
    CHECK(q.req.nFromMs == at(2026, 11, 10, 0, 0));
    CHECK(q.req.nToMs == nNow);
    CHECK(q.req.nLastN == 0);
    CHECK(q.req.nMaxRows == kCpkMaxRows);
    CHECK(q.nShift == -1);
    CHECK(q.span.nFromMs == at(2026, 11, 10, 0, 0));
    CHECK(q.span.nToMs == nNow + 1);
    f.ePeriod = CpkPeriod::Shift;   // 20261109 ZJH 本班：此刻那一班开始以来，只留这一班
    q = cpkStatsQueryOf(f, def, nNow);
    REQUIRE(q.bValid);
    CHECK(q.req.nFromMs == at(2026, 11, 9, 20, 0));
    CHECK(q.req.nToMs == nNow);
    CHECK(q.nShift == 1);
    f.ePeriod = CpkPeriod::Yesterday;   // 20261109 ZJH 昨天：整天，止含 = 今天零点前一毫秒
    q = cpkStatsQueryOf(f, def, nNow);
    REQUIRE(q.bValid);
    CHECK(q.req.nFromMs == at(2026, 11, 9, 0, 0));
    CHECK(q.req.nToMs == at(2026, 11, 10, 0, 0) - 1);
    CHECK(q.span.nToMs == at(2026, 11, 10, 0, 0));
    f.ePeriod = CpkPeriod::Last7Days;   // 20261109 ZJH 近 7 天：6 天前零点起
    q = cpkStatsQueryOf(f, def, nNow);
    REQUIRE(q.bValid);
    CHECK(q.req.nFromMs == at(2026, 11, 4, 0, 0));
    CHECK(q.req.nToMs == nNow);
    f.ePeriod = CpkPeriod::Custom;      // 20261109 ZJH 自定义：原样（都含）+ 选了白班
    f.nCustomFromMs = at(2026, 11, 1, 6, 0);
    f.nCustomToMs = at(2026, 11, 2, 6, 0);
    f.nShift = 0;
    q = cpkStatsQueryOf(f, def, nNow);
    REQUIRE(q.bValid);
    CHECK(q.req.nFromMs == at(2026, 11, 1, 6, 0));
    CHECK(q.req.nToMs == at(2026, 11, 2, 6, 0));
    CHECK(q.nShift == 0);
    f.strRecipe.clear();                // 20261109 ZJH 全部配方：不筛
    CHECK(cpkStatsQueryOf(f, def, nNow).req.strRecipe.isEmpty());
    f.nCustomFromMs = at(2026, 11, 3, 0, 0);   // 20261109 ZJH 起比止晚：不查、说原因
    q = cpkStatsQueryOf(f, def, nNow);
    CHECK_FALSE(q.bValid);
    CHECK_FALSE(q.strWhy.isEmpty());
    f.nCustomFromMs = at(2026, 11, 1, 6, 0);
    f.nShift = 5;                       // 20261109 ZJH 没有这一班
    CHECK_FALSE(cpkStatsQueryOf(f, def, nNow).bValid);
    f.nShift = -1;
    f.strStation.clear();               // 20261109 ZJH 没选工位
    CHECK_FALSE(cpkStatsQueryOf(f, def, nNow).bValid);
    f.strStation = QStringLiteral("S1");
    f.ePeriod = CpkPeriod::Shift;       // 20261109 ZJH 本班但此刻在空档里
    const CpkShiftTable gap{shift(QStringLiteral("早"), 6, 0, 14, 0), shift(QStringLiteral("中"), 14, 0, 22, 0)};
    q = cpkStatsQueryOf(f, gap, at(2026, 11, 9, 23, 0));
    CHECK_FALSE(q.bValid);
    CHECK_FALSE(q.strWhy.isEmpty());
}

TEST_CASE("CPK3 parts in a shift: keeps the parts whose own time is in that shift, both halves of a night shift; -1 keeps all") {
    const CpkShiftTable def = cpkDefaultShifts();
    const QVector<CpkPart> vecParts{partAt(at(2026, 11, 9, 7, 59), 1), partAt(at(2026, 11, 9, 8, 0), 2), partAt(at(2026, 11, 9, 19, 59), 3),
                                    partAt(at(2026, 11, 9, 20, 0), 4), partAt(at(2026, 11, 9, 23, 0), 5), partAt(at(2026, 11, 10, 2, 0), 6)};
    auto fnValues = [](const QVector<CpkPart>& vec) {
        QVector<double> v;
        for (const CpkPart& p : vec) v << p.vecValues.at(0).at(0);
        return v;
    };
    CHECK(fnValues(cpkPartsInShift(vecParts, def, 0)) == QVector<double>{2, 3});
    CHECK(fnValues(cpkPartsInShift(vecParts, def, 1)) == QVector<double>{1, 4, 5, 6});
    CHECK(cpkPartsInShift(vecParts, def, -1).size() == 6);
}

TEST_CASE("CPK3 histogram: Sturges bins, equal width from min to max with the max in the last bin, counts add up, NaN skipped; the normal curve uses the mean and the n-1 sigma") {
    CHECK(cpkSturgesBins(0) == 0);
    CHECK(cpkSturgesBins(1) == 1);
    CHECK(cpkSturgesBins(2) == 2);
    CHECK(cpkSturgesBins(8) == 4);
    CHECK(cpkSturgesBins(9) == 5);
    CHECK(cpkSturgesBins(30) == 6);
    CHECK(cpkSturgesBins(200000) == 19);
    const double dNan = std::numeric_limits<double>::quiet_NaN();
    // 20261109 ZJH 1..8：4 箱、宽 1.75 → [1, 2.75) [2.75, 4.5) [4.5, 6.25) [6.25, 8]，各 2 件；均值 4.5、离差平方和 42 → σ = √6
    const CpkHistogram h = cpkHistogramOf({1, 2, 3, 4, 5, 6, 7, 8, dNan});
    CHECK(h.n == 8);
    REQUIRE(h.nBins == 4);
    CHECK(h.dLo == doctest::Approx(1.0));
    CHECK(h.dWidth == doctest::Approx(1.75));
    CHECK(h.vecCounts == QVector<int>{2, 2, 2, 2});
    CHECK(h.dMean == doctest::Approx(4.5));
    CHECK(h.dSigma == doctest::Approx(std::sqrt(6.0)));
    CHECK(h.bCurve);
    const double dPeak = 8 * 1.75 / (std::sqrt(2.0 * 3.14159265358979323846) * std::sqrt(6.0));   // 20261109 ZJH n·w·φ(0)/σ
    CHECK(cpkNormalCountAt(h, 4.5) == doctest::Approx(dPeak).epsilon(1e-9));
    CHECK(cpkNormalCountAt(h, 4.5 + std::sqrt(6.0)) == doctest::Approx(dPeak * std::exp(-0.5)).epsilon(1e-9));
    // 20261109 ZJH 不等分的一组：最大值落进最后一箱，合计 = n
    const CpkHistogram h2 = cpkHistogramOf({0.0, 0.1, 0.1, 0.2, 9.0});
    CHECK(h2.nBins == 4);
    CHECK(h2.vecCounts == QVector<int>{4, 0, 0, 1});
    // 20261109 ZJH 与能力计算同一个整体 σ（偏心那一组）
    CHECK(cpkHistogramOf(kOffCentre).dSigma == doctest::Approx(computeCpk(kOffCentre, spec(9.0, 11.0)).dSigmaOverall));
    // 20261109 ZJH 全同值：一箱、宽度看得见、不画曲线
    const CpkHistogram hc = cpkHistogramOf({5.0, 5.0, 5.0});
    CHECK(hc.nBins == 1);
    CHECK(hc.vecCounts == QVector<int>{3});
    CHECK(hc.dWidth > 0.0);
    CHECK(hc.dLo < 5.0);
    CHECK(hc.binLeft(1) > 5.0);
    CHECK_FALSE(hc.bCurve);
    CHECK(cpkNormalCountAt(hc, 5.0) == 0.0);
    const CpkHistogram he = cpkHistogramOf({dNan});   // 20261109 ZJH 没有有限值
    CHECK(he.n == 0);
    CHECK(he.nBins == 0);
}

TEST_CASE("CPK3 cpkOnlyStep: a step that only changes the spec table or a station's CPK items is CPK-only; any other change, a mixed step, no change or unreadable JSON is not") {
    Solution sol = twoStations();
    QString strErr;
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径"))}, &strErr));
    UndoSession session(sol);
    const QByteArray b0 = session.currentSnapshot();
    CpkSpecMap m;
    m.insert(QStringLiteral("cA"), spec(9.5, 10.5));
    setCpkSpecs(sol, m);
    const QByteArray b1 = session.currentSnapshot();
    CHECK(cpkOnlyStep(b0, b1));   // 20261109 ZJH 只改规格
    CHECK(cpkOnlyStep(b1, b0));   // 20261109 ZJH 反过来（撤销方向）同样
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径")),
                                                    cpkItem(QStringLiteral("cB"), QStringLiteral("S1"), QStringLiteral("卡尺"), QStringLiteral("宽度"))}, &strErr));
    const QByteArray b2 = session.currentSnapshot();
    CHECK(cpkOnlyStep(b1, b2));   // 20261109 ZJH 只加统计项
    sol.stations[1].trigger = TriggerMode::Hardware;   // 20261109 ZJH 改了别的（工位触发）
    const QByteArray b3 = session.currentSnapshot();
    CHECK_FALSE(cpkOnlyStep(b2, b3));
    m.insert(QStringLiteral("cB"), spec(1.0, 2.0));
    setCpkSpecs(sol, m);
    sol.stations[1].trigger = TriggerMode::Software;   // 20261109 ZJH 一步里 CPK 与别的一起改
    const QByteArray b4 = session.currentSnapshot();
    CHECK_FALSE(cpkOnlyStep(b3, b4));
    CHECK_FALSE(cpkOnlyStep(b4, b4));                  // 20261109 ZJH 没改
    CHECK_FALSE(cpkOnlyStep(QByteArrayLiteral("not json"), b4));
}

TEST_CASE("CPK3 CpkStore this-shift range: keeps the parts since the current shift began, rolls over at the shift change, is empty outside every shift; the fetch asks from the shift start") {
    Solution sol = twoStations();
    QString strErr;
    REQUIRE(setCpkItems(sol, QStringLiteral("S1"), {cpkItem(QStringLiteral("cA"), QStringLiteral("S1"), QStringLiteral("找圆"), QStringLiteral("直径"))}, &strErr));
    CpkStore store(sol);
    qint64 nNow = at(2026, 11, 9, 19, 58);
    store.setClockFn([&nNow] { return nNow; });
    CpkFetchRequest lastReq;   // 20261109 ZJH 最后一次请求
    std::atomic_int nCalls{0};
    store.setFetchFn([&](const CpkFetchRequest& req, const std::atomic_bool&) {
        ++nCalls;
        lastReq = req;
        CpkFetchResult res;
        res.bOk = true;
        return res;
    });
    REQUIRE(waitIdle(store));
    store.setShifts(cpkDefaultShifts());
    CpkRange r;
    r.eKind = CpkRange::Kind::Shift;
    store.setRange(r);
    REQUIRE(waitIdle(store));
    CHECK(store.currentShift() == 0);
    CHECK(lastReq.nFromMs == at(2026, 11, 9, 8, 0));   // 20261109 ZJH 白班开始
    CHECK(lastReq.nLastN == 0);
    const auto fnPart = [](qint64 nTs, quint64 nSeq, double d) { return keyedView(QStringLiteral("S1"), nTs, nSeq, {chk(QStringLiteral("找圆"), QStringLiteral("直径"), d)}); };
    store.onRecord(fnPart(at(2026, 11, 9, 7, 59), 1, 1.0));   // 20261109 ZJH 夜班的件：不算本班
    store.onRecord(fnPart(at(2026, 11, 9, 8, 0), 2, 2.0));
    store.onRecord(fnPart(at(2026, 11, 9, 19, 58), 3, 3.0));
    CHECK(store.valuesOf(QStringLiteral("S1"), QStringLiteral("cA")) == QVector<double>{2.0, 3.0});
    nNow = at(2026, 11, 9, 20, 1);   // 20261109 ZJH 换班：来一件就只剩夜班的
    store.onRecord(fnPart(at(2026, 11, 9, 20, 1), 4, 4.0));
    CHECK(store.currentShift() == 1);
    CHECK(store.valuesOf(QStringLiteral("S1"), QStringLiteral("cA")) == QVector<double>{4.0});
    // 20261109 ZJH 系统页换了班次表（三班，16:00 起是晚班）：本班按新表、从新的班头重查，窗口里同一班的件留着
    int nBefore = nCalls.load();
    store.setShifts({shift(QStringLiteral("早"), 0, 0, 8, 0), shift(QStringLiteral("中"), 8, 0, 16, 0), shift(QStringLiteral("晚"), 16, 0, 0, 0)});
    REQUIRE(waitIdle(store));
    CHECK(nCalls.load() == nBefore + 1);
    CHECK(lastReq.nFromMs == at(2026, 11, 9, 16, 0));
    CHECK(store.currentShift() == 2);
    CHECK(store.valuesOf(QStringLiteral("S1"), QStringLiteral("cA")) == QVector<double>{4.0});
    // 20261109 ZJH 换成有空档的班次表、此刻在空档里：窗口空，不查（没有「本班」可查）
    nNow = at(2026, 11, 9, 23, 0);
    nBefore = nCalls.load();
    store.setShifts({shift(QStringLiteral("早"), 6, 0, 14, 0), shift(QStringLiteral("中"), 14, 0, 22, 0)});
    REQUIRE(waitIdle(store));
    CHECK(store.currentShift() == -1);
    CHECK(store.partCount(QStringLiteral("S1")) == 0);
    CHECK(nCalls.load() == nBefore);
    // 20261109 ZJH 范围不是本班时换班次表不重查
    r.eKind = CpkRange::Kind::LastN;
    store.setRange(r);
    REQUIRE(waitIdle(store));
    const int nAfter = nCalls.load();
    store.setShifts(cpkDefaultShifts());
    REQUIRE(waitIdle(store));
    CHECK(nCalls.load() == nAfter);
}
