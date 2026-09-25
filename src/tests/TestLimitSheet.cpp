// 20260925 ZJH B8：判定上下限总表的纯逻辑——行从检查项与图集来、只列判定档的键、现值读方案（缺键按规格缺省）、
// 实测图集优先产线其次、越限判断、格子文字与输入解析（不给人看哨兵）
#include <doctest/doctest.h>
#include "LimitSheet.h"
#include "PluginHost.h"
#include "ToolRegistry.h"

#include <QCoreApplication>

using namespace quartz;
using namespace quartz::ui;
using namespace quartz::vision;

namespace {
ToolRegistry& reg() { static ToolRegistry s; static bool b = false; if (!b) { PluginHost h; h.loadAll(QCoreApplication::applicationDirPath() + "/plugins/tools", s); b = true; } return s; }

Flow makeFlow() {
    Flow f;
    FlowNode blob; blob.strName = "斑点"; blob.strType = "Blob";
    blob.params.set("countMax", 3.0);   // 上限写了 3；下限没写，按规格缺省（不限）
    f.nodes = {blob};
    return f;
}
abi::CheckItem item(const QString& strSource, const QString& strName) {
    abi::CheckItem ci;
    ci.strNode = strSource.section('.', 0, 0);
    ci.strName = strName;
    ci.strSource = strSource;
    ci.strUnit = "个";
    return ci;
}
ItemStats stats(const QString& strSource, int n, double dMin, double dMax) {
    ItemStats st;
    st.strStation = "工位1";
    st.strNode = strSource.section('.', 0, 0);
    st.strName = "个数";
    st.strSource = strSource;
    st.n = n;
    st.dMin = dMin;
    st.dMax = dMax;
    st.dMean = (dMin + dMax) / 2;
    return st;
}
}

TEST_CASE("B8 总表: 只列判定档的键，现值读方案、缺键按规格缺省") {
    // 「斑点.count」有判定档 countMin/countMax；「斑点.area」对应的 areaMin/areaMax 是分割用的现场档，不列
    const QVector<LimitSheetRow> rows = buildLimitSheet(makeFlow(), reg(), {item("斑点.count", "个数"), item("斑点.area", "面积"), item("没这个节点.count", "个数")}, {}, {});
    REQUIRE(rows.size() == 1);
    const LimitSheetRow& r = rows.first();
    CHECK(r.strNode == QStringLiteral("斑点"));
    CHECK(r.keys.strMinKey == QStringLiteral("countMin"));
    CHECK(r.keys.strMaxKey == QStringLiteral("countMax"));
    CHECK(r.dMax == doctest::Approx(3.0));
    CHECK(abi::CheckItem::unlimited(r.dMin));                           // 没写 → 规格缺省（不限）
    CHECK(limitCellText(r.dMin, true, r.nDecimals) == QStringLiteral("不限"));
    CHECK(limitCellText(r.dMax, true, r.nDecimals) == QStringLiteral("3"));
    CHECK(r.seen == LimitSheetRow::Seen::None);
    CHECK(seenCellText(r) == QStringLiteral("未运行"));
}

TEST_CASE("B8 总表: 实测图集优先，其次产线；越限判断") {
    // 产线给了三件（其中 5 > 上限 3），但有图集时用图集
    const LineValuesFn fnLine = [](const QString&, const QString&) { return QVector<double>{1.0, 2.0, 5.0}; };
    const QVector<LimitSheetRow> withSet = buildLimitSheet(makeFlow(), reg(), {item("斑点.count", "个数")}, {stats("斑点.count", 20, 2.0, 4.0)}, fnLine);
    REQUIRE(withSet.size() == 1);
    CHECK(withSet[0].seen == LimitSheetRow::Seen::ImageSet);
    CHECK(withSet[0].n == 20);
    CHECK(withSet[0].bHasImageSet);
    CHECK(withSet[0].bOutside);                                          // 图集最大 4 > 上限 3
    CHECK(seenCellText(withSet[0]).contains(QStringLiteral("图集 20 张")));
    // 没有图集：退到产线
    const QVector<LimitSheetRow> line = buildLimitSheet(makeFlow(), reg(), {item("斑点.count", "个数")}, {}, fnLine);
    REQUIRE(line.size() == 1);
    CHECK(line[0].seen == LimitSheetRow::Seen::Line);
    CHECK(line[0].n == 3);
    CHECK(line[0].nNg == 1);
    CHECK(seenCellText(line[0]).contains(QStringLiteral("1 件超限")));
    // 只在图集里出现过的项（产线还没跑）也列
    const QVector<LimitSheetRow> setOnly = buildLimitSheet(makeFlow(), reg(), {}, {stats("斑点.count", 5, 1.0, 2.0)}, {});
    REQUIRE(setOnly.size() == 1);
    CHECK_FALSE(setOnly[0].bOutside);
}

TEST_CASE("B8 总表: 格子文字与输入解析，不给人看哨兵") {
    CHECK(limitCellText(12.0, false, 2) == QStringLiteral("—"));        // 没有这一边的键
    CHECK(limitCellText(12.50, true, 2) == QStringLiteral("12.5"));     // 去尾零
    CHECK(limitCellText(1e9, true, 2) == QStringLiteral("不限"));
    double d = 0.0;
    CHECK(parseLimitCell(QString(), true, &d));
    CHECK(d == -1e9);                                                    // 清空下限 = 放开
    CHECK(parseLimitCell(QStringLiteral("不限"), false, &d));
    CHECK(d == 1e9);
    CHECK(parseLimitCell(QStringLiteral(" 12.5 "), false, &d));
    CHECK(d == doctest::Approx(12.5));
    CHECK_FALSE(parseLimitCell(QStringLiteral("abc"), true, &d));
    CHECK_FALSE(parseLimitCell(QStringLiteral("—"), true, &d));
    CHECK_FALSE(parseLimitCell(QStringLiteral("inf"), true, &d));
}

// 20260925 ZJH P3 复查 R8：改限 / 撤回之后实测列要按新限值重算——原先超限件数按 max(1, 旧值) 估，撤回后越限标记不重算
TEST_CASE("P3 复查 R8: 限值变了，实测的超限件数与越限标记按保存的逐件值重算") {
    const LineValuesFn fnLine = [](const QString&, const QString&) { return QVector<double>{1.0, 2.0, 5.0}; };
    QVector<LimitSheetRow> rows = buildLimitSheet(makeFlow(), reg(), {item("斑点.count", "个数")}, {}, fnLine);
    REQUIRE(rows.size() == 1);
    LimitSheetRow& r = rows[0];
    CHECK(r.nNg == 1);                 // 上限 3：5 超
    r.dMax = 1.5;                      // 收紧：2 和 5 都超
    recomputeSeen(r);
    CHECK(r.nNg == 2);
    CHECK(r.bOutside);
    r.dMax = 10.0;                     // 放宽：一件都不超
    recomputeSeen(r);
    CHECK(r.nNg == 0);
    CHECK_FALSE(r.bOutside);
    // 图集行：只有极值，越限标记跟着限值走
    QVector<LimitSheetRow> setRows = buildLimitSheet(makeFlow(), reg(), {}, {stats("斑点.count", 20, 2.0, 4.0)}, {});
    REQUIRE(setRows.size() == 1);
    CHECK(setRows[0].bOutside);        // 4 > 3
    setRows[0].dMax = 5.0;
    recomputeSeen(setRows[0]);
    CHECK_FALSE(setRows[0].bOutside);
}

