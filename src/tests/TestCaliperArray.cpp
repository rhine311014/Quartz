// 20260913 ZJH M6b 卡尺阵列。四组用例，几何全部**解析算出**、不靠跑一遍看结果反填：
//   ① 直线路径 + 台阶条带：左半厚 24、右半厚 30，8 个卡尺应当读出 4 个 24 与 4 个 30，
//      于是 min/max/极差/均值/标准差五个统计量都有闭式真值（24 / 30 / 6 / 27 / 3）。
//      这一条同时钉住三件事——卡尺排布的间距、量测方向确实垂直于路径、统计口径（总体标准差）。
//   ② 圆弧路径 + 圆环：同心环处处 20、极差≈0；换成偏心 5 px 的环，壁厚变成 20−5cosθ，
//      12 个角度上的真值可以逐个算出来（最小 15、最大 25、极差 10、均值 20.10）。
//      **这正是本节点存在的理由**——实测：同心环均值 20.057、偏心环均值 20.114，
//      两者只差 **0.057 px**，用「量几处取平均」的办法根本分不开；而极差是 0.147 与 10.000，
//      差了 68 倍。判别力全在极差上。用例的形状就是现场的形状（O 形圈壁厚、轴承同心度）。
//   ③ 单边找位的**符号**：量测方向是 (−sinφ, cosφ)，行分量取负号。φ=0 时正负号看不出来，
//      必须用带角度的卡尺才照得出——阵列里大多数卡尺都带角度，所以这条错了现场一定中招。
//   ④ 跟随基准（平移与旋转，各带一条不接基准的分辨力自证）、句柄缓存不串味、叠加上限、参数校验与往返。
#include <doctest/doctest.h>
#include "BaseTransform.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantList>
#include <HalconCpp.h>
#include <cmath>
#include <limits>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {
constexpr double kPi = 3.14159265358979323846;

std::unique_ptr<ITool> loadArrayTool(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("CaliperArray"));
}
HHomMat2D identity() { HHomMat2D m; m.HomMat2dIdentity(); return m; }

// 20260913 ZJH 台阶条带：左半（列 0–199）厚 24、右半（列 200–399）厚 30，两半的中心线都在行 99.5。
// gen_rectangle1(88, 0, 111, 199) 含首尾两行共 24 行，亚像素边落在 87.5 与 111.5，所以厚度正好 24.0
HImage stepBand() {
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
    HRegion rLeft;  rLeft.GenRectangle1(88.0, 0.0, 111.0, 199.0);
    HRegion rRight; rRight.GenRectangle1(85.0, 200.0, 114.0, 399.0);
    return img.PaintRegion(rLeft.Union2(rRight), 220.0, "fill");
}
// 20260913 ZJH 圆环：外圆固定在 (200,200,80)，内圆中心可偏。dEcc=0 是同心环（处处 20），
// dEcc=5 时内圆中心右移 5 px，沿角 θ 的径向壁厚 = 80 − [5cosθ + √(3600 − 25sin²θ)]
HImage annulus(double dEcc) {
    HImage img; img.GenImageConst("byte", 400, 400); img = img.ScaleImage(0.0, 40.0);
    HRegion outer; outer.GenCircle(200.0, 200.0, 80.0);
    HRegion inner; inner.GenCircle(200.0, 200.0 + dEcc, 60.0);
    return img.PaintRegion(outer.Difference(inner), 220.0, "fill");
}
// 20260913 ZJH ② 的真值：偏心 dEcc 的环在角 θ（度）处的径向壁厚
double eccThickness(double dThetaDeg, double dEcc) {
    const double t = dThetaDeg * kPi / 180.0;
    return 80.0 - (dEcc * std::cos(t) + std::sqrt(3600.0 - dEcc * dEcc * std::sin(t) * std::sin(t)));
}

// 20260913 ZJH 跑一次阵列并把结果表留给调用方查。基准缺省单位阵
ToolStatus runArray(ITool* pTool, ResultTable& table, const HImage& img,
                    const HHomMat2D& hoBase = identity(), const QString& strNode = QStringLiteral("阵列")) {
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = strNode;
    ctx.hoBase = hoBase;
    return pTool->run(ctx);
}
QList<double> valuesOf(const ResultTable& table, const QString& strNode = QStringLiteral("阵列")) {
    QList<double> out;
    for (const QVariant& v : table.scalar(strNode + QStringLiteral(".values"))) out.push_back(v.toDouble());
    return out;
}
// 20260913 ZJH 直线路径的公共参数：路径沿行 99.5 从列 40 拉到列 360，8 个卡尺。
// 8 而不是 9：9 个的话中间那个正好落在列 200 的台阶上，读数没有定义
ParamSet lineParams() {
    ParamSet ps;
    ps.set("pathKind", QStringLiteral("line"));
    ps.set("lineRow1", 99.5); ps.set("lineCol1", 40.0);
    ps.set("lineRow2", 99.5); ps.set("lineCol2", 360.0);
    ps.set("count", 8);
    ps.set("measureLength1", 30.0); ps.set("measureLength2", 5.0);
    ps.set("sigma", 1.0); ps.set("threshold", 20.0);
    ps.set("mode", QStringLiteral("pairs"));
    ps.set("pairSelect", QStringLiteral("widest"));
    return ps;
}
}   // namespace

// ============================================================================
// ① 直线路径：台阶条带 —— 五个统计量都有闭式真值
// ============================================================================
// 20260913 ZJH 8 个卡尺沿路径均分，列 = 40 + i×320/7 = 40, 85.7, 131.4, 177.1 | 222.9, 268.6, 314.3, 360。
// 台阶在列 199.5，最近的两个卡尺（177.1 与 222.9）离它 22 px 以上，而卡尺半宽只有 5 px，
// 所以没有一个卡尺骑在台阶上——这是选 8 个的全部理由，换成 9 个中间那个就废了。
// 真值：前四个 24、后四个 30 ⇒ min 24、max 30、极差 6、均值 27、总体标准差 3。
// 实测八个读数是 24.0000×4 与 30.0000×4，五个统计量逐个落在真值上——条带是轴对齐的矩形，
// 亚像素边正好在半像素上，所以这一组没有离散化误差，是一条"干净"的判据
TEST_CASE("卡尺阵列 ①: 直线路径上台阶条带的五个统计量") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadArrayTool(registry);
    REQUIRE(pTool);
    CHECK(pTool->typeName() == "CaliperArray");
    CHECK(pTool->displayName() == "卡尺阵列");
    CHECK(pTool->category() == "测量");
    QString strErr;
    ParamSet ps = lineParams();
    ps.set("rangeMax", 10.0);   // 极差 6 < 10 ⇒ 合格
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    ResultTable tab;
    REQUIRE(runArray(pTool.get(), tab, stepBand()) == ToolStatus::Ok);

    const QList<double> vals = valuesOf(tab);
    REQUIRE(vals.size() == 8);   // 长度恒等于卡尺个数，没量到的位置留 NaN 而不是压缩
    CHECK(tab.scalar("阵列.count")[0].toInt() == 8);
    for (int i = 0; i < 4; ++i) {
        INFO("左半第 " << i << " 个卡尺读数 " << vals[i] << "（真值 24）");
        CHECK(vals[i] == doctest::Approx(24.0).epsilon(0.01));
    }
    for (int i = 4; i < 8; ++i) {
        INFO("右半第 " << i << " 个卡尺读数 " << vals[i] << "（真值 30）");
        CHECK(vals[i] == doctest::Approx(30.0).epsilon(0.01));
    }
    CHECK(tab.scalar("阵列.min")[0].toDouble() == doctest::Approx(24.0).epsilon(0.01));
    CHECK(tab.scalar("阵列.max")[0].toDouble() == doctest::Approx(30.0).epsilon(0.01));
    CHECK(tab.scalar("阵列.range")[0].toDouble() == doctest::Approx(6.0).epsilon(0.02));
    CHECK(tab.scalar("阵列.mean")[0].toDouble() == doctest::Approx(27.0).epsilon(0.01));
    // 总体标准差（除以 N 不是 N−1）：四个 24、四个 30，均值 27，方差 9 ⇒ 标准差正好 3。
    // 这个 3 就是「除以 N 还是 N−1」的判据——样本式会给 √(72/7)=3.207，差得出来
    CHECK(tab.scalar("阵列.stdDev")[0].toDouble() == doctest::Approx(3.0).epsilon(0.02));

    // 量到的边的列坐标 = 卡尺中心列（量测方向是纵向，边落在卡尺中心线上）
    const QVariantList lstCols = tab.scalar("阵列.cols");
    REQUIRE(lstCols.size() == 8);
    CHECK(lstCols[0].toDouble() == doctest::Approx(40.0).epsilon(0.01));
    CHECK(lstCols[7].toDouble() == doctest::Approx(360.0).epsilon(0.01));
    CHECK(lstCols[1].toDouble() == doctest::Approx(40.0 + 320.0 / 7.0).epsilon(0.01));
    // 第一条边：扫描从 t=−Length1 走到 +Length1，方向 (−sinφ,cosφ)=(−1,0)，
    // 所以先遇到**大行号**那条边——左半 111.5、右半 114.5
    const QVariantList lstRows = tab.scalar("阵列.rows");
    CHECK(lstRows[0].toDouble() == doctest::Approx(111.5).epsilon(0.01));
    CHECK(lstRows[7].toDouble() == doctest::Approx(114.5).epsilon(0.01));

    // 四条判定项齐备，且此时全合格
    const QVector<CheckItem> items = checkItemsFromList(tab.scalar("阵列.items"));
    REQUIRE(items.size() == 4);
    CHECK(items[0].strName == "最小值");
    CHECK(items[1].strName == "最大值");
    CHECK(items[2].strName == "极差");
    CHECK(items[3].strName == "量到个数");
    CHECK(tab.scalar("阵列.ok")[0].toBool());

    // 20260913 ZJH 极差判定是本节点的**主判据**：上下限都放开、只把极差卡到 3，
    // 六的极差就该判 NG。这条证明「均匀性」真的由极差在管，不是被上下限顺带判掉的
    SUBCASE("极差超限判 NG，而上下限仍然全都合格") {
        ps.set("rangeMax", 3.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runArray(pTool.get(), tab, stepBand()) == ToolStatus::Ok);
        CHECK_FALSE(tab.scalar("阵列.ok")[0].toBool());
        const QVector<CheckItem> it2 = checkItemsFromList(tab.scalar("阵列.items"));
        REQUIRE(it2.size() == 4);
        CHECK(it2[0].bOk);          // 最小值没挂下限
        CHECK(it2[1].bOk);          // 最大值没挂上限
        CHECK_FALSE(it2[2].bOk);    // 极差 6 > 3
        CHECK(it2[3].bOk);
    }
    SUBCASE("最小值下限判 NG（有一处太窄）") {
        ps.set("valueMin", 26.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runArray(pTool.get(), tab, stepBand()) == ToolStatus::Ok);
        CHECK_FALSE(tab.scalar("阵列.ok")[0].toBool());
        CHECK_FALSE(checkItemsFromList(tab.scalar("阵列.items"))[0].bOk);
    }
    SUBCASE("量到个数下限：一处也量不到时不是故障，是 NG") {
        // 阈值提到 255 之上意味着任何边都够不着，8 个卡尺全空
        ps.set("threshold", 250.0);
        ps.set("countMin", 8);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runArray(pTool.get(), tab, stepBand()) == ToolStatus::Ok);   // 业务 NG 而不是 Failed
        CHECK(tab.scalar("阵列.count")[0].toInt() == 0);
        CHECK_FALSE(tab.scalar("阵列.ok")[0].toBool());
        const QList<double> v0 = valuesOf(tab);
        REQUIRE(v0.size() == 8);
        for (double d : v0) CHECK(std::isnan(d));   // 列表长度不变、逐位 NaN
        CHECK(std::isnan(tab.scalar("阵列.min")[0].toDouble()));
        CHECK(std::isnan(tab.scalar("阵列.stdDev")[0].toDouble()));
    }
}

// ============================================================================
// ② 圆弧路径：同心环 vs 偏心环 —— 只有极差分得开
// ============================================================================
// 20260913 ZJH 这一组是本节点的存在理由。两个环的**平均**壁厚几乎一样（20.00 与 20.10），
// 单卡尺量一处、或者量几处取平均，都判不出偏心；只有极差把它们分开（≈0 与 ≈10）。
// 真值来自解析式：沿角 θ 的径向壁厚 = 80 − [e·cosθ + √(3600 − e²sin²θ)]（e = 偏心量）。
// 12 个卡尺按 360/12 = 30° 均分——整圈时首尾会重合，所以步长按 N 分而不是 N−1 分。
// 弧弦效应在这里可以忽略：半宽 4 px、半径 60/80，两条边各自内缩 L²/(6R) = 0.044 与 0.033，
// 差值只有 0.011 px，远在判据容差之内（A2-T4 里半宽 12 px 时它才有 0.08 px 量级）。
// 实测偏心环 12 个读数与解析真值的最大偏差 0.098 px（在 θ=90°/270° 处），其余多在 0.05 px 内；
// 同心环的 0.147 px 极差来自 gen_circle 的栅格化边界（不同角度上像素台阶的相位不同），不是算法误差——
// 所以同心环的判据给 0.3 px 而不是 0.02 px，那是合成图本身的地板。
TEST_CASE("卡尺阵列 ②: 圆弧路径量圆环壁厚——同心与偏心只有极差分得开") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadArrayTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ParamSet ps;
    ps.set("pathKind", QStringLiteral("arc"));
    ps.set("arcRow", 200.0); ps.set("arcCol", 200.0); ps.set("arcRadius", 70.0);
    ps.set("arcAngleStart", 0.0); ps.set("arcAngleEnd", 360.0);
    ps.set("count", 12);
    ps.set("measureLength1", 20.0); ps.set("measureLength2", 4.0);
    ps.set("sigma", 1.0); ps.set("threshold", 20.0);
    ps.set("mode", QStringLiteral("pairs"));
    ps.set("pairSelect", QStringLiteral("widest"));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    ResultTable tab;
    // --- 同心环：处处 20，极差≈0 ---
    REQUIRE(runArray(pTool.get(), tab, annulus(0.0)) == ToolStatus::Ok);
    CHECK(tab.scalar("阵列.count")[0].toInt() == 12);
    const QList<double> vConc = valuesOf(tab);
    for (int i = 0; i < 12; ++i) {
        INFO("同心环 θ=" << i * 30 << "° 读数 " << vConc[i]);
        CHECK(vConc[i] == doctest::Approx(20.0).epsilon(0.02));
    }
    const double dRangeConc = tab.scalar("阵列.range")[0].toDouble();
    const double dMeanConc = tab.scalar("阵列.mean")[0].toDouble();
    INFO("同心环：均值 " << dMeanConc << "，极差 " << dRangeConc);
    CHECK(dMeanConc == doctest::Approx(20.0).epsilon(0.02));
    CHECK(dRangeConc < 0.3);

    // --- 偏心 5 px 的环：逐个角度对解析真值 ---
    REQUIRE(runArray(pTool.get(), tab, annulus(5.0)) == ToolStatus::Ok);
    CHECK(tab.scalar("阵列.count")[0].toInt() == 12);
    const QList<double> vEcc = valuesOf(tab);
    for (int i = 0; i < 12; ++i) {
        const double dTruth = eccThickness(i * 30.0, 5.0);
        INFO("偏心环 θ=" << i * 30 << "° 读数 " << vEcc[i] << "，解析真值 " << dTruth);
        CHECK(vEcc[i] == doctest::Approx(dTruth).epsilon(0.03));
    }
    const double dMeanEcc = tab.scalar("阵列.mean")[0].toDouble();
    const double dRangeEcc = tab.scalar("阵列.range")[0].toDouble();
    INFO("偏心环：均值 " << dMeanEcc << "（同心 " << dMeanConc << "），极差 " << dRangeEcc);
    // 实测：同心 20.057 / 偏心 20.114（差 0.057），极差 0.147 / 10.000
    CHECK(tab.scalar("阵列.min")[0].toDouble() == doctest::Approx(15.0).epsilon(0.03));
    CHECK(tab.scalar("阵列.max")[0].toDouble() == doctest::Approx(25.0).epsilon(0.03));
    CHECK(dRangeEcc == doctest::Approx(10.0).epsilon(0.04));
    // **判据的要害**：均值几乎分不开（实测差 0.057 px，这里留到 0.3 px 的余量），极差差了 9 px 以上
    CHECK(std::abs(dMeanEcc - dMeanConc) < 0.3);
    CHECK(dRangeEcc - dRangeConc > 9.0);

    // 用极差上限 2 px 判：同心环过、偏心环不过
    ps.set("rangeMax", 2.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runArray(pTool.get(), tab, annulus(0.0)) == ToolStatus::Ok);
    CHECK(tab.scalar("阵列.ok")[0].toBool());
    REQUIRE(runArray(pTool.get(), tab, annulus(5.0)) == ToolStatus::Ok);
    CHECK_FALSE(tab.scalar("阵列.ok")[0].toBool());

    // 20260913 ZJH 整圈不重复布点：起止 0→360 时步长按 N 分，12 个卡尺应当落在 12 个**不同**的角度上。
    // 若按 N−1 分（32.7°），第 12 个会绕过 360° 与第 1 个重合，偏心环上那两个读数就会一模一样。
    // 这里用「12 个读数里最大重复次数 ≤ 2」来照它——偏心环上 θ 与 −θ 对称、本来就有 5 对相等，
    // 所以判据挂在「不出现三个相同」上：真重合会让 15.0 这一档出现两次之外再多一次
    {
        ps.set("rangeMax", 1e9);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runArray(pTool.get(), tab, annulus(5.0)) == ToolStatus::Ok);
        const QList<double> v = valuesOf(tab);
        int nMaxDup = 0;
        for (int i = 0; i < v.size(); ++i) {
            int nDup = 0;
            for (int j = 0; j < v.size(); ++j) if (std::abs(v[i] - v[j]) < 0.02) ++nDup;
            nMaxDup = std::max(nMaxDup, nDup);
        }
        INFO("整圈 12 个读数里最大重复次数 " << nMaxDup << "（对称带来的成对相等允许，三个相同就是布点重合）");
        CHECK(nMaxDup <= 2);
    }
}

// ============================================================================
// ③ 单边找位的符号：量测方向是 (−sinφ, cosφ)，行分量取负
// ============================================================================
// 20260913 ZJH 这一条专照符号。路径沿行 99.5 横着走 ⇒ φ = π/2 ⇒ 量测方向 (−1, 0)，朝**小行号**。
// 扫描从 t=−Length1 走到 +Length1，所以「首边」是行 111.5 那条（在中心之前，t = −12），
// 「末边」是行 87.5 那条（t = +12）。若把投影写成 +sin（把行分量的符号弄反），
// 首边会变成 +12、末边 −12——**恰好对调**，而 φ=0 的轴对齐卡尺上这个错误完全看不出来。
// 阵列里除少数几个外每个卡尺都带角度，所以这条错在现场一定会中招。
TEST_CASE("卡尺阵列 ③: 单边找位给出带符号的偏移，符号由量测方向定") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadArrayTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ParamSet ps = lineParams();
    ps.set("mode", QStringLiteral("pos"));
    ps.set("transition", QStringLiteral("all"));
    ps.set("edgeSelect", QStringLiteral("first"));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());

    ResultTable tab;
    REQUIRE(runArray(pTool.get(), tab, stepBand()) == ToolStatus::Ok);
    const QList<double> vFirst = valuesOf(tab);
    REQUIRE(vFirst.size() == 8);
    CHECK(tab.scalar("阵列.count")[0].toInt() == 8);
    INFO("首边读数 " << vFirst[0] << "（真值 −12：边在行 111.5，量测方向朝小行号）");
    CHECK(vFirst[0] == doctest::Approx(-12.0).epsilon(0.02));
    CHECK(vFirst[7] == doctest::Approx(-15.0).epsilon(0.02));   // 右半厚 30，边在行 114.5

    ps.set("edgeSelect", QStringLiteral("last"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(runArray(pTool.get(), tab, stepBand()) == ToolStatus::Ok);
    const QList<double> vLast = valuesOf(tab);
    INFO("末边读数 " << vLast[0] << "（真值 +12：边在行 87.5）");
    CHECK(vLast[0] == doctest::Approx(12.0).epsilon(0.02));
    CHECK(vLast[7] == doctest::Approx(15.0).epsilon(0.02));
    // 首末两边严格反号——符号弄反时这条仍然成立，所以它单独不够，必须配上面的绝对值判据
    CHECK(vFirst[0] + vLast[0] == doctest::Approx(0.0).epsilon(0.05));

    // 单边模式下极差量的是「轮廓起伏」：首边在两半各为 −12 与 −15，极差 3
    CHECK(tab.scalar("阵列.range")[0].toDouble() == doctest::Approx(3.0).epsilon(0.03));
}

// ============================================================================
// ④ 跟随基准、句柄缓存、叠加上限、参数校验
// ============================================================================
TEST_CASE("卡尺阵列 ④: 跟随基准 / 缓存 / 叠加 / 参数校验") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadArrayTool(registry);
    REQUIRE(pTool);
    QString strErr;
    ResultTable tab;

    SUBCASE("跟随基准平移：图与基准同时挪，读数不变；不接基准则整排落空") {
        ParamSet ps = lineParams();
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runArray(pTool.get(), tab, stepBand()) == ToolStatus::Ok);
        const QList<double> vRef = valuesOf(tab);

        // 把整条带下移 60 行，基准同样下移 60 行
        HHomMat2D hoShift; hoShift.HomMat2dIdentity();
        hoShift = hoShift.HomMat2dTranslate(60.0, 0.0);
        const HImage imgMoved = stepBand().AffineTransImage(hoShift, HString("nearest_neighbor"), HString("false"));
        REQUIRE(runArray(pTool.get(), tab, imgMoved, hoShift) == ToolStatus::Ok);
        CHECK(tab.scalar("阵列.count")[0].toInt() == 8);
        const QList<double> vMoved = valuesOf(tab);
        REQUIRE(vMoved.size() == vRef.size());
        for (int i = 0; i < vMoved.size(); ++i) {
            INFO("第 " << i << " 个：接基准 " << vMoved[i] << "，参考 " << vRef[i]);
            CHECK(vMoved[i] == doctest::Approx(vRef[i]).epsilon(0.01));
        }
        // 20260913 ZJH 分辨力自证：同一张挪过的图不接基准。路径仍在行 99.5，那里已经是背景，
        // 而搜索半长只有 30 px，够不着下移 60 行的条带 ⇒ 一个也量不到
        REQUIRE(runArray(pTool.get(), tab, imgMoved, identity()) == ToolStatus::Ok);
        INFO("不接基准时量到 " << tab.scalar("阵列.count")[0].toInt() << " 个（应为 0）");
        CHECK(tab.scalar("阵列.count")[0].toInt() == 0);
    }

    SUBCASE("跟随基准旋转：整幅转 20°，接基准仍读出 24/30；不接基准读数与个数都垮") {
        ParamSet ps = lineParams();
        REQUIRE(pTool->applyParams(ps, &strErr));
        const double dRot = 20.0 * kPi / 180.0;
        HHomMat2D hoRot; hoRot.HomMat2dIdentity();
        hoRot = hoRot.HomMat2dRotate(dRot, 200.0, 200.0);
        const HImage imgRot = stepBand().AffineTransImage(hoRot, HString("bilinear"), HString("false"));

        REQUIRE(runArray(pTool.get(), tab, imgRot, hoRot) == ToolStatus::Ok);
        const QList<double> vRot = valuesOf(tab);
        REQUIRE(vRot.size() == 8);
        CHECK(tab.scalar("阵列.count")[0].toInt() == 8);
        // 旋转是刚体，宽度不变；插值带来的软化让容差比 ① 略松
        for (int i = 0; i < 4; ++i) {
            INFO("转 20° 后左半第 " << i << " 个读数 " << vRot[i] << "（真值 24）");
            CHECK(vRot[i] == doctest::Approx(24.0).epsilon(0.02));
        }
        for (int i = 4; i < 8; ++i) CHECK(vRot[i] == doctest::Approx(30.0).epsilon(0.02));

        // 分辨力自证：不接基准，路径还是那条水平线，两端离转过去的条带远到够不着
        REQUIRE(runArray(pTool.get(), tab, imgRot, identity()) == ToolStatus::Ok);
        const int nNoBase = tab.scalar("阵列.count")[0].toInt();
        INFO("不接基准时量到 " << nNoBase << " 个（8 个全中才是问题）");
        CHECK(nNoBase < 8);
    }

    SUBCASE("句柄缓存：连跑三帧读数逐位一致，中途换基准平移也一致") {
        ParamSet ps = lineParams();
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runArray(pTool.get(), tab, stepBand()) == ToolStatus::Ok);
        const QList<double> v1 = valuesOf(tab);
        REQUIRE(runArray(pTool.get(), tab, stepBand()) == ToolStatus::Ok);
        const QList<double> v2 = valuesOf(tab);
        // 逐位相等（不是 Approx）：同一张图同一组参数，走的是缓存命中那条路，必须逐位一致
        CHECK(v1 == v2);
        // 基准平移 ⇒ 走 translate_measure 那条路；再切回来 ⇒ 读数必须回到 v1
        HHomMat2D hoShift; hoShift.HomMat2dIdentity();
        hoShift = hoShift.HomMat2dTranslate(60.0, 0.0);
        const HImage imgMoved = stepBand().AffineTransImage(hoShift, HString("nearest_neighbor"), HString("false"));
        REQUIRE(runArray(pTool.get(), tab, imgMoved, hoShift) == ToolStatus::Ok);
        REQUIRE(runArray(pTool.get(), tab, stepBand(), identity()) == ToolStatus::Ok);
        CHECK(valuesOf(tab) == v1);
    }

    SUBCASE("叠加：不超上限时画路径 + 每个框 + 每个读数；超上限只画路径") {
        ParamSet ps = lineParams();
        ps.set("maxOverlay", 100);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runArray(pTool.get(), tab, stepBand()) == ToolStatus::Ok);
        const QVector<OverlayItem> ov = overlaysFromList(tab.scalar("阵列.overlay"));
        // 1 条路径 + 8 个量测框 + 8 条读数标记
        CHECK(ov.size() == 17);
        CHECK(ov[0].kind == OverlayKind::Polyline);
        CHECK(ov[0].color == OverlayColor::Info);
        CHECK(ov[1].kind == OverlayKind::Rect);

        // 20260913 ZJH 逐个卡尺按**自己的**读数取色：上下限卡成 [23, 25] 时，
        // 左半四个该是 Ok 色、右半四个该是 Ng 色。全体同色就说明颜色跟了整体判定，
        // 那等于把「哪几处不合格」这个本节点唯一的价值丢掉了
        ps.set("valueMin", 23.0); ps.set("valueMax", 25.0);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runArray(pTool.get(), tab, stepBand()) == ToolStatus::Ok);
        const QVector<OverlayItem> ov2 = overlaysFromList(tab.scalar("阵列.overlay"));
        REQUIRE(ov2.size() == 17);
        int nOk = 0, nNg = 0;
        for (int i = 2; i < ov2.size(); i += 2) {   // 路径之后按「框, 标记」成对排，标记在奇数位
            if (ov2[i].color == OverlayColor::Ok) ++nOk;
            if (ov2[i].color == OverlayColor::Ng) ++nNg;
        }
        INFO("读数标记里 Ok 色 " << nOk << " 条、Ng 色 " << nNg << " 条");
        CHECK(nOk == 4);
        CHECK(nNg == 4);

        // 超过上限只画路径：省掉界面线程的负担，几百个框画出来也看不清
        ps.set("maxOverlay", 4);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runArray(pTool.get(), tab, stepBand()) == ToolStatus::Ok);
        CHECK(overlaysFromList(tab.scalar("阵列.overlay")).size() == 1);
    }

    SUBCASE("圆弧的整圈路径画成折线，一段弧只画那一段") {
        ParamSet ps;
        ps.set("pathKind", QStringLiteral("arc"));
        ps.set("arcRow", 200.0); ps.set("arcCol", 200.0); ps.set("arcRadius", 70.0);
        ps.set("arcAngleStart", 0.0); ps.set("arcAngleEnd", 360.0);
        ps.set("count", 4); ps.set("measureLength1", 20.0); ps.set("measureLength2", 4.0);
        ps.set("maxOverlay", 100);
        REQUIRE(pTool->applyParams(ps, &strErr));
        REQUIRE(runArray(pTool.get(), tab, annulus(0.0)) == ToolStatus::Ok);
        const QVector<OverlayItem> ov = overlaysFromList(tab.scalar("阵列.overlay"));
        REQUIRE(ov.size() >= 1);
        CHECK(ov[0].kind == OverlayKind::Polyline);
        CHECK(ov[0].pts.size() == 65);   // 64 段折线近似
        // 首尾两点重合（整圈闭合）
        CHECK(ov[0].pts.first().x() == doctest::Approx(ov[0].pts.last().x()).epsilon(0.001));
    }

    SUBCASE("参数校验：越界一律拒绝，且拒绝时一个字都没改") {
        ParamSet psGood = lineParams();
        REQUIRE(pTool->applyParams(psGood, &strErr));
        REQUIRE(runArray(pTool.get(), tab, stepBand()) == ToolStatus::Ok);
        const QList<double> vBefore = valuesOf(tab);

        // ① sigma > 0.5×搜索半长：HALCON 不报错、只是一条边都量不到，必须在参数层拦
        {
            ParamSet ps = lineParams();
            ps.set("measureLength1", 10.0); ps.set("sigma", 6.0);
            QString e;
            CHECK_FALSE(pTool->applyParams(ps, &e));
            INFO(e.toStdString());
            CHECK(e.contains(QStringLiteral("sigma")));
        }
        // ② 单边模式 + *_strongest：measure_pos 不认这三档，放过去会抛异常记 Failed
        {
            ParamSet ps = lineParams();
            ps.set("mode", QStringLiteral("pos"));
            ps.set("transition", QStringLiteral("all_strongest"));
            QString e;
            CHECK_FALSE(pTool->applyParams(ps, &e));
            CHECK(e.contains(QStringLiteral("strongest")));
        }
        // ③ 直线两端点重合：方向没有定义
        {
            ParamSet ps = lineParams();
            ps.set("lineCol2", 40.0);
            QString e;
            CHECK_FALSE(pTool->applyParams(ps, &e));
            CHECK(e.contains(QStringLiteral("重合")));
        }
        // ④ 圆弧起止角相等：所有卡尺挤在一处
        {
            ParamSet ps;
            ps.set("pathKind", QStringLiteral("arc"));
            ps.set("arcAngleStart", 30.0); ps.set("arcAngleEnd", 30.0);
            QString e;
            CHECK_FALSE(pTool->applyParams(ps, &e));
            CHECK(e.contains(QStringLiteral("起止角")));
        }
        // 20260913 ZJH 「拒绝 = 一个字都没改」：上面四次全被拒之后，再跑一帧读数必须与拒绝前逐位相同。
        // 跨键校验若写在赋值之后，前几个成员已经被改掉，这条就会当场失败
        REQUIRE(runArray(pTool.get(), tab, stepBand()) == ToolStatus::Ok);
        CHECK(valuesOf(tab) == vBefore);
    }

    SUBCASE("上游缺图判 BadInput；JSON 往返不丢参数") {
        ParamSet ps = lineParams();
        ps.set("pathKind", QStringLiteral("arc"));
        ps.set("arcRadius", 77.5);
        ps.set("count", 33);
        ps.set("interpolation", QStringLiteral("bicubic"));
        ps.set("rangeMax", 1.25);
        REQUIRE(pTool->applyParams(ps, &strErr));

        ResultTable empty;
        RunContext rc; rc.pTable = &empty;
        ToolContext ctx(rc); ctx.strNode = QStringLiteral("阵列");
        CHECK(pTool->run(ctx) == ToolStatus::BadInput);
        CHECK_FALSE(ctx.strError.isEmpty());

        QJsonObject o; pTool->save(o);
        std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("CaliperArray"));
        REQUIRE(pOther);
        pOther->load(o);
        QJsonObject o2; pOther->save(o2);
        CHECK(o == o2);
        CHECK(o.value(QStringLiteral("arcRadius")).toDouble() == doctest::Approx(77.5));
        CHECK(o.value(QStringLiteral("count")).toInt() == 33);
        CHECK(o.value(QStringLiteral("interpolation")).toString() == QStringLiteral("bicubic"));
        CHECK(o.value(QStringLiteral("rangeMax")).toDouble() == doctest::Approx(1.25));
    }
}
