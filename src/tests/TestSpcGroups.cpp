// 20260928 ZJH ⑤b P7b（设计修订 v2 R13）：SPC 面板两级选择与「各穴对比」的纯逻辑（src/09界面/统计/SpcGroups.h）——
// 按「工位 · 节点 · 项」分组、组内穴位升序；各组的字；规则位的写法；各穴对比行（n / 均值 / σ / Cpk / 判异，Cpk 最低的标最差）
#include <doctest/doctest.h>
#include "SpcGroups.h"
#include "DisplayPack.h"

#include <cmath>
#include <limits>
#include <memory>

using namespace quartz::ui;

namespace {
SpcKey key(const char* szStation, const char* szNode, const char* szItem, int nCavity) {
    return SpcKey{QString::fromUtf8(szStation), QString::fromUtf8(szNode), QString::fromUtf8(szItem), nCavity};
}
// 20260928 ZJH 一件：卡尺 · 宽度，各穴一个样本（穴位模式）；NaN = 这一穴空（引擎对空穴不出项）
RecordView cavityRecord(const QVector<double>& vecVals) {
    auto pPack = std::make_shared<quartz::vision::DisplayPack>();
    for (int k = 0; k < vecVals.size(); ++k) {
        if (std::isnan(vecVals[k])) continue;
        quartz::abi::CheckItem item;
        item.strNode = QStringLiteral("卡尺");
        item.strName = QStringLiteral("宽度");
        item.dValue = vecVals[k];
        item.dMin = 9.0;
        item.dMax = 11.0;
        item.bOk = quartz::abi::CheckItem::inRange(item.dValue, 9.0, 11.0);
        item.nInstance = k;
        item.bCavity = true;
        pPack->items.push_back(item);
    }
    RecordView v;
    v.strStation = QStringLiteral("工位1");
    v.pDisplay = pPack;
    return v;
}
}   // namespace

TEST_CASE("⑤b P7b SPC 分组: 按工位 · 节点 · 项分组、组的顺序按第一次出现，组内穴位升序；不分穴与分穴的区分") {
    const QVector<SpcKey> vecKeys = {key("工位1", "找圆", "直径", -1), key("工位1", "卡尺", "宽度", 1), key("工位1", "卡尺", "宽度", 0),
                                     key("工位2", "找圆", "直径", -1), key("工位1", "卡尺", "宽度", 2)};
    const QVector<SpcItemGroup> vecGroups = spcItemGroups(vecKeys);
    REQUIRE(vecGroups.size() == 3);   // 同名同节点、不同工位是两组
    CHECK(vecGroups[0].strItem == QStringLiteral("直径"));
    CHECK(vecGroups[0].vecCavities == QVector<int>{-1});
    CHECK_FALSE(vecGroups[0].isCavity());
    CHECK(vecGroups[1].strNode == QStringLiteral("卡尺"));
    CHECK(vecGroups[1].vecCavities == QVector<int>{0, 1, 2});   // 升序，不按加入顺序
    CHECK(vecGroups[1].isCavity());
    CHECK(vecGroups[2].strStation == QStringLiteral("工位2"));
    CHECK(spcItemText(vecGroups[0]) == QStringLiteral("找圆 · 直径"));
    CHECK(spcItemText(vecGroups[1]) == QStringLiteral("卡尺 · 宽度（3 穴）"));
    // 同一项换过模式：不分穴那条排最前，穴数不算它
    const QVector<SpcItemGroup> vecMixed = spcItemGroups({key("工位1", "卡尺", "宽度", 1), key("工位1", "卡尺", "宽度", -1)});
    REQUIRE(vecMixed.size() == 1);
    CHECK(vecMixed[0].vecCavities == QVector<int>{-1, 1});
    CHECK(vecMixed[0].isCavity());
    CHECK(spcItemText(vecMixed[0]) == QStringLiteral("卡尺 · 宽度（1 穴）"));
    CHECK(spcItemGroups({}).isEmpty());
}

TEST_CASE("⑤b P7b SPC 分组: 穴位与规则的写法") {
    CHECK(spcCavityText(2) == QStringLiteral("3 号穴"));
    CHECK(spcCavityText(-1) == QStringLiteral("不分穴"));
    CHECK(spcRulesText(0) == QStringLiteral("—"));
    CHECK(spcRulesText(spcRuleBit(SpcRule::R2NineSameSide) | spcRuleBit(SpcRule::R5TwoOfThree)) == QStringLiteral("②、⑤"));
    CHECK(spcRulesText(spcRuleBit(SpcRule::R8EightOutC)) == QStringLiteral("⑧"));
}

TEST_CASE("⑤b P7b 各穴对比: 每穴一行 n / 均值 / σ / Cpk / 判异，Cpk 最低的那一穴标最差") {
    SpcStore store(50, 2000);
    // 20260928 ZJH 三个穴都在 10.0 附近交替，摆幅不同：1 号穴 ±0.05（Cpk 高）、2 号穴 ±0.4（Cpk 最低）、3 号穴 ±0.1
    for (int i = 0; i < 50; ++i) {
        const double s = (i % 2 == 0) ? 1.0 : -1.0;
        store.onRecord(cavityRecord({10.0 + 0.05 * s, 10.0 + 0.4 * s, 10.0 + 0.1 * s}));
    }
    const QVector<SpcItemGroup> vecGroups = spcItemGroups(store.keys());
    REQUIRE(vecGroups.size() == 1);
    QVector<SpcCavityRow> vecRows = spcCavityRows(store, vecGroups[0]);
    REQUIRE(vecRows.size() == 3);
    for (int k = 0; k < 3; ++k) {
        CHECK(vecRows[k].nCavity == k);
        CHECK(vecRows[k].n == 50);
        CHECK(vecRows[k].dMean == doctest::Approx(10.0).epsilon(0.001));
        CHECK(vecRows[k].bHasSigma);
        CHECK(vecRows[k].bHasCpk);
        CHECK(vecRows[k].nActiveRules == 0);
    }
    CHECK(vecRows[0].dCpk > vecRows[2].dCpk);
    CHECK(vecRows[2].dCpk > vecRows[1].dCpk);
    CHECK_FALSE(vecRows[0].bWorst);
    CHECK(vecRows[1].bWorst);   // 2 号穴 Cpk 最低
    CHECK_FALSE(vecRows[2].bWorst);
    // 20260928 ZJH 之后 3 号穴连续 12 点偏上（规则 ②），判异列带上它
    for (int i = 0; i < 12; ++i) {
        const double s = (i % 2 == 0) ? 1.0 : -1.0;
        store.onRecord(cavityRecord({10.0 + 0.05 * s, 10.0 + 0.4 * s, 10.1}));
    }
    vecRows = spcCavityRows(store, vecGroups[0]);
    REQUIRE(vecRows.size() == 3);
    CHECK(vecRows[2].nActiveRules == spcRuleBit(SpcRule::R2NineSameSide));
    CHECK(vecRows[0].nActiveRules == 0);
}

TEST_CASE("⑤b P7b 各穴对比: 基线没冻结没有 σ / Cpk，也不标最差；组里取不到的序列跳过") {
    SpcStore store(50, 2000);
    for (int i = 0; i < 10; ++i) store.onRecord(cavityRecord({10.0 + ((i % 2 == 0) ? 0.1 : -0.1), 10.0}));
    const QVector<SpcItemGroup> vecGroups = spcItemGroups(store.keys());
    REQUIRE(vecGroups.size() == 1);
    const QVector<SpcCavityRow> vecRows = spcCavityRows(store, vecGroups[0]);
    REQUIRE(vecRows.size() == 2);
    CHECK(vecRows[0].n == 10);
    CHECK(vecRows[0].dMean == doctest::Approx(10.0).epsilon(0.01));   // 当前整体均值（基线没冻结时基线中心还是 0）
    CHECK_FALSE(vecRows[0].bHasSigma);
    CHECK_FALSE(vecRows[0].bHasCpk);
    CHECK_FALSE(vecRows[0].bWorst);
    CHECK_FALSE(vecRows[1].bWorst);
    // 组里有一条序列已经取不到（例如被清掉）：跳过，不出空行
    SpcItemGroup g = vecGroups[0];
    g.vecCavities << 7;
    CHECK(spcCavityRows(store, g).size() == 2);
    // 只有一穴有 Cpk（2 号穴前 10 件空着，没攒够基线）：一个谈不上最差，不标
    SpcStore two(50, 2000);
    const double dNan = std::numeric_limits<double>::quiet_NaN();
    for (int i = 0; i < 50; ++i) {
        const double s = (i % 2 == 0) ? 1.0 : -1.0;
        two.onRecord(cavityRecord({10.0 + 0.1 * s, i < 10 ? dNan : 10.0 + 0.3 * s}));
    }
    const QVector<SpcItemGroup> vecTwo = spcItemGroups(two.keys());
    REQUIRE(vecTwo.size() == 1);
    const QVector<SpcCavityRow> rowsTwo = spcCavityRows(two, vecTwo[0]);
    REQUIRE(rowsTwo.size() == 2);
    CHECK(rowsTwo[0].bHasCpk);
    CHECK_FALSE(rowsTwo[1].bHasCpk);
    CHECK(rowsTwo[1].n == 40);
    CHECK_FALSE(rowsTwo[0].bWorst);
    CHECK_FALSE(rowsTwo[1].bWorst);
}
