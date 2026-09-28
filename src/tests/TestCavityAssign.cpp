// 20260928 ZJH ⑤b P5b 固定穴位的共用几何（src/06检测工具/00公共/CavityAssign.h，设计修订 v2 R9）：
// 解析示教的穴位、容差（自动 / 单穴 / 钳住）、归位（分数高先占、被占记重复、超差算穴位外）、按穴对齐、两项检查的值与说明、穴位叠加；
// 以及跟随基准的登记允许同类型多条、「依赖键有内容就读」
#include <doctest/doctest.h>
#include "CavityAssign.h"
#include "CheckItem.h"
#include "InstanceRegions.h"   // 20260928 ZJH ⑤b P6：穴位数 / 模型指纹 / 改动摘要
#include "NodeRefs.h"
#include "Overlay.h"
#include "ParamSet.h"
#include "ResultTable.h"
#include <cmath>
#include <limits>

using namespace quartz::abi;
namespace cavity = quartz::tools::cavity;

TEST_CASE("⑤b P5b 穴位: 解析 [{r,c}]——空串 / 坏 JSON / 缺坐标的不认，x = 列、y = 行") {
    CHECK(cavity::parseCavities(QString()).isEmpty());
    CHECK(cavity::parseCavities(QStringLiteral("不是 JSON")).isEmpty());
    const QVector<QPointF> vec = cavity::parseCavities(QStringLiteral(R"js([{"r":10,"c":20},{"r":30},{"r":50,"c":60}])js"));
    REQUIRE(vec.size() == 2);
    CHECK(vec[0] == QPointF(20, 10));
    CHECK(vec[1] == QPointF(60, 50));
}

TEST_CASE("⑤b P5b 穴位: 容差——自动 = 相邻穴最小间距的一半；单穴 = 模型区短边的一半；用户值大于半间距钳住") {
    const QVector<QPointF> three = {QPointF(0, 0), QPointF(100, 0), QPointF(250, 0)};   // 间距 100 / 150：半间距 50
    bool bClamped = true;
    CHECK(cavity::toleranceOf(three, 0.0, 40.0, &bClamped) == 50.0);
    CHECK_FALSE(bClamped);
    CHECK(cavity::toleranceOf(three, 30.0, 40.0, &bClamped) == 30.0);
    CHECK_FALSE(bClamped);
    CHECK(cavity::toleranceOf(three, 80.0, 40.0, &bClamped) == 50.0);
    CHECK(bClamped);
    CHECK(cavity::toleranceOf({QPointF(5, 5)}, 0.0, 40.0, &bClamped) == 20.0);    // 单穴：模型区短边的一半
    CHECK(cavity::toleranceOf({QPointF(5, 5)}, 70.0, 40.0, &bClamped) == 70.0);   // 单穴没有邻穴，不钳
    CHECK_FALSE(bClamped);
}

TEST_CASE("⑤b P5b 穴位: 归位——分数高的先认最近的穴；被占记重复算穴位外；超差 / NaN 算穴位外；按穴对齐与各穴有料") {
    const QVector<QPointF> cav = {QPointF(100, 100), QPointF(300, 100), QPointF(500, 100)};   // 三穴在行 100、列 100 / 300 / 500
    // 找到的四个（行, 列, 分数）：1 号穴一个 0.9；1 号穴旁边又一个 0.8（重复）；3 号穴一个 0.7；远处一个 0.95（穴位外）
    const QVector<cavity::Hit> hits = {{100, 104, 0.9}, {100, 130, 0.8}, {102, 498, 0.7}, {400, 300, 0.95}};
    const cavity::Assign a = cavity::assign(cav, hits, 50.0);
    CHECK(a.vecHitOfCavity == QVector<int>{0, -1, 2});
    CHECK(a.nFilled == 2);
    CHECK(a.vecOutside == QVector<int>{3, 1});   // 按分数从高到低处理：远处 0.95 先被判穴位外
    CHECK(a.vecDup == QVector<int>{1, 0, 0});
    CHECK(cavity::filledList(a) == QVariantList{true, false, true});
    CHECK(cavity::firstFilled(a) == 0);
    const QVariantList al = cavity::aligned(a, {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c"), QStringLiteral("d")});
    REQUIRE(al.size() == 3);
    CHECK(al[0].toString() == QStringLiteral("a"));
    CHECK_FALSE(al[1].isValid());   // 空穴：无效值占位
    CHECK(al[2].toString() == QStringLiteral("c"));
    // 同一穴旁两个：分数高的占到（与找到的顺序无关）
    CHECK(cavity::assign(cav, {{100, 104, 0.6}, {100, 130, 0.8}}, 50.0).vecHitOfCavity == QVector<int>{1, -1, -1});
    // NaN 位置不归任何穴
    const cavity::Assign c = cavity::assign(cav, {{std::numeric_limits<double>::quiet_NaN(), 100, 0.9}}, 50.0);
    CHECK(c.nFilled == 0);
    CHECK(c.vecOutside == QVector<int>{0});
    // 离穴正好等于容差：算在内
    CHECK(cavity::assign(cav, {{100, 150, 0.9}}, 50.0).nFilled == 1);
    // 一个都没归上：k0 = -1
    CHECK(cavity::firstFilled(cavity::assign(cav, {}, 50.0)) == -1);
}

TEST_CASE("⑤b P5b 穴位: 两项检查——有料穴数 [N,N] 点名空穴；穴位外上限 0 点名重复与超差；叠加每穴一圈一号") {
    const QVector<QPointF> cav = {QPointF(100, 100), QPointF(300, 100), QPointF(500, 100)};
    const QVector<cavity::Hit> hits = {{100, 104, 0.9}, {100, 130, 0.8}, {400, 300, 0.95}};
    const cavity::Assign a = cavity::assign(cav, hits, 50.0);
    const CheckItem itF = cavity::filledItem(a, QStringLiteral("匹配.filled"));
    CHECK(itF.strName == QStringLiteral("有料穴数"));
    CHECK(itF.strSource == QStringLiteral("匹配.filled"));
    CHECK(itF.dValue == 1.0);
    CHECK(itF.dMin == 3.0);
    CHECK(itF.dMax == 3.0);
    CHECK_FALSE(itF.bOk);
    CHECK(itF.strNote == QStringLiteral("空：2、3 号"));
    const CheckItem itO = cavity::outsideItem(a, QStringLiteral("匹配.outside"));
    CHECK(itO.strName == QStringLiteral("穴位外"));
    CHECK(itO.dValue == 2.0);
    CHECK(itO.dMax == 0.0);
    CHECK_FALSE(itO.bOk);
    CHECK(itO.strNote == QStringLiteral("1 号穴有 2 个；穴位外 1 个"));
    // 三穴都齐：两项都通过、没有说明
    const cavity::Assign full = cavity::assign(cav, {{100, 100, 0.9}, {100, 300, 0.9}, {100, 500, 0.9}}, 50.0);
    CHECK(cavity::filledItem(full, QString()).bOk);
    CHECK(cavity::filledItem(full, QString()).strNote.isEmpty());
    CHECK(cavity::outsideItem(full, QString()).bOk);
    CHECK(cavity::outsideItem(full, QString()).strNote.isEmpty());
    // 叠加：每穴一个圈（有料且合格的绿、其余红）+ 一个号码（空穴「k 空」），穴位外的每个一个「外」
    const QVector<OverlayItem> ov = overlaysFromList(cavity::overlays(cav, a, hits, 50.0, {true, false, false}));
    QVector<OverlayColor> vecRing;
    QStringList lstText;
    QVector<QPointF> vecTagAt;   // 20260928 ZJH ⑤b P8：各文字画在哪
    for (const OverlayItem& it : ov) {
        if (it.kind == OverlayKind::Circle) {
            vecRing << it.color;
            CHECK(it.dRadius == 50.0);   // 圈的半径就是容差
        }
        if (it.kind == OverlayKind::Text) {
            lstText << it.strText;
            if (!it.pts.isEmpty()) vecTagAt << it.pts.first();
        }
    }
    CHECK(vecRing == QVector<OverlayColor>{OverlayColor::Ok, OverlayColor::Ng, OverlayColor::Ng});
    CHECK(lstText == QStringList{QStringLiteral("1"), QStringLiteral("2 空"), QStringLiteral("3 空"), QStringLiteral("外"), QStringLiteral("外")});
    // 20260928 ZJH ⑤b P8：号码画在穴位中心（有料时压在件上，与变长的「#k」同一种读法；原来在圈的右上角，缩小看不见）
    REQUIRE(vecTagAt.size() == 5);
    for (int k = 0; k < 3; ++k) CHECK(vecTagAt[k] == cav[k]);
}

TEST_CASE("⑤b P5b 穴位: 一次写齐——列表按穴对齐、cavityFilled、filled / outside、count = 找到的全部") {
    ResultTable t;
    const QVector<QPointF> cav = {QPointF(100, 100), QPointF(300, 100)};
    const cavity::Assign a = cavity::assign(cav, {{100, 300, 0.9}, {500, 500, 0.8}}, 50.0);   // 2 号穴一个、远处一个
    cavity::writeAligned(t, QStringLiteral("匹配"), a, {{QStringLiteral("rows"), {100.0, 500.0}}}, 2);
    const QVariantList rows = t.scalar(QStringLiteral("匹配.rows"));
    REQUIRE(rows.size() == 2);
    CHECK_FALSE(rows[0].isValid());
    CHECK(rows[1].toDouble() == 100.0);
    CHECK(t.scalar(QStringLiteral("匹配.cavityFilled")) == QVariantList{false, true});
    CHECK(t.scalar(QStringLiteral("匹配.filled")) == QVariantList{1});
    CHECK(t.scalar(QStringLiteral("匹配.outside")) == QVariantList{1});
    CHECK(t.scalar(QStringLiteral("匹配.count")) == QVariantList{2});   // count = filled + outside
}

TEST_CASE("⑤b P5b 跟随基准: 同类型多条任一条满足就读；「依赖键有内容就读」认非空、不认空串与 []") {
    using quartz::vision::followsBase;
    ParamSet ps;
    CHECK_FALSE(followsBase(QStringLiteral("NccMatch"), ps, nullptr));                 // 没示教穴位：不读
    ps.set(QStringLiteral("cavities"), QStringLiteral("[]"));
    CHECK_FALSE(followsBase(QStringLiteral("NccMatch"), ps, nullptr));                 // 空数组：不读
    ps.set(QStringLiteral("cavities"), QStringLiteral(R"js([{"r":1,"c":2}])js"));
    CHECK(followsBase(QStringLiteral("NccMatch"), ps, nullptr));                       // 示教了穴位：读
    ParamSet psShape;
    CHECK_FALSE(followsBase(QStringLiteral("ShapeMatch"), psShape, nullptr));          // 整幅图搜索：不读
    psShape.set(QStringLiteral("searchMode"), QStringLiteral("roi"));
    CHECK(followsBase(QStringLiteral("ShapeMatch"), psShape, nullptr));                // 指定区域：读（原来的那一条照旧）
    CHECK(followsBase(QStringLiteral("Caliper"), ParamSet(), nullptr));               // 无条件的照旧
}

// 20260928 ZJH ⑤b P5b：形状 / 形变匹配两条登记（「指定区域」与「示教了穴位」）任一满足就读——原先第一条就定了，整幅搜索 + 穴位会读不到基准
TEST_CASE("⑤b P5b 跟随基准: 形状 / 形变匹配整幅搜索但示教了穴位也读；指定区域没示教穴位照旧读") {
    using quartz::vision::followsBase;
    for (const QString& strType : {QStringLiteral("ShapeMatch"), QStringLiteral("DeformableMatch")}) {
        INFO(strType.toStdString());
        ParamSet ps;
        ps.set(QStringLiteral("searchMode"), QStringLiteral("full"));
        CHECK_FALSE(followsBase(strType, ps, nullptr));
        ps.set(QStringLiteral("cavities"), QStringLiteral(R"js([{"r":1,"c":2}])js"));
        CHECK(followsBase(strType, ps, nullptr));        // 第二条（cavities）满足
        ps.set(QStringLiteral("cavities"), QString());
        ps.set(QStringLiteral("searchMode"), QStringLiteral("roi"));
        CHECK(followsBase(strType, ps, nullptr));        // 第一条（searchMode=roi）满足
    }
}

// 20260928 ZJH ⑤b P6（R11）：视觉内核的三件——穴位数（与算子解析同口径）、模型指纹（只随决定件落点的参数变）、审计摘要
TEST_CASE("⑤b P6 穴位数 / 模型指纹 / 改动摘要") {
    using namespace quartz::vision;
    CHECK(cavityCountOf(QStringLiteral(R"js([{"r":1,"c":2},{"r":3}])js")) == 1);
    CHECK(cavityCountOf(QString()) == 0);
    ParamSet ps;
    ps.set(QStringLiteral("refImage"), QStringLiteral("a.png"));
    ps.set(QStringLiteral("trainRequest"), 1);
    const QString strFp = cavityModelFingerprint(QStringLiteral("NccMatch"), ps, nullptr);
    CHECK(strFp.size() == 16);
    ParamSet psScore = ps;
    psScore.set(QStringLiteral("minScore"), 0.9);   // 查找期参数：件落点不变，指纹不变
    CHECK(cavityModelFingerprint(QStringLiteral("NccMatch"), psScore, nullptr) == strFp);
    ParamSet psRetrain = ps;
    psRetrain.set(QStringLiteral("trainRequest"), 2);   // 重训：指纹变
    CHECK(cavityModelFingerprint(QStringLiteral("NccMatch"), psRetrain, nullptr) != strFp);
    ParamSet psOrigin = ps;
    psOrigin.set(QStringLiteral("originRow"), 5.0);   // 形状匹配的原点偏移会挪件落点：进指纹；灰度匹配没有这个键
    CHECK(cavityModelFingerprint(QStringLiteral("ShapeMatch"), psOrigin, nullptr) != cavityModelFingerprint(QStringLiteral("ShapeMatch"), ps, nullptr));
    CHECK(cavityModelFingerprint(QStringLiteral("NccMatch"), psOrigin, nullptr) == strFp);
    CHECK(cavityModelFingerprint(QStringLiteral("Caliper"), ps, nullptr).isEmpty());   // 不是三个匹配
    const QString strThree = QStringLiteral(R"js([{"r":1,"c":1},{"r":1,"c":100},{"r":1,"c":200}])js");
    CavityChange chg = cavityChangeSummary(strThree, QStringLiteral(R"js([{"r":1,"c":1},{"r":1,"c":200}])js"));
    CHECK(chg.strFrom == QStringLiteral("3 个穴"));
    CHECK(chg.strTo == QStringLiteral("2 个穴（删 2 号）"));
    CHECK(cavityChangeSummary(QString(), strThree).strTo == QStringLiteral("3 个穴（示教）"));
    CHECK(cavityChangeSummary(strThree, QString()).strTo == QStringLiteral("0 个穴（清空）"));
    CHECK(cavityChangeSummary(strThree, QStringLiteral(R"js([{"r":1,"c":200},{"r":1,"c":100},{"r":1,"c":1}])js")).strTo == QStringLiteral("3 个穴（重新编号）"));
    CHECK(cavityChangeSummary(strThree, QStringLiteral(R"js([{"r":1,"c":1},{"r":1,"c":100},{"r":1,"c":200},{"r":1,"c":300}])js")).strTo
          == QStringLiteral("4 个穴（加 1 个）"));
    CHECK(cavityChangeSummary(strThree, strThree).strTo == QStringLiteral("3 个穴（没变）"));
    CHECK(cavityChangeSummary(strThree, QStringLiteral(R"js([{"r":1,"c":1},{"r":1,"c":100},{"r":1,"c":300}])js")).strTo
          == QStringLiteral("3 个穴（删 3 号，加 1 个）"));
}
