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

TEST_CASE("⑤b P3d 总表：按（节点, 来源, 名称）去重——逐个的 N 条并成一行、同来源不同名不并；逐个的样本写「次」、图集写「张 · 测量 次」") {
    QVector<abi::CheckItem> vecInst;
    for (int k = 0; k < 3; ++k) {
        abi::CheckItem ci = item("斑点.count", "个数");
        ci.nInstance = k;
        vecInst << ci;
    }
    const LineValuesFn fnLine = [](const QString&, const QString&) { return QVector<double>{1.0, 2.0, 5.0}; };
    const QVector<LimitSheetRow> rows = buildLimitSheet(makeFlow(), reg(), vecInst, {}, fnLine);
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].bPerInstance);
    CHECK(seenCellText(rows[0]).contains(QStringLiteral("产线近 3 次")));
    CHECK(seenCellText(rows[0]).contains(QStringLiteral("1 次超限")));
    ItemStats st = stats("斑点.count", 6, 2.0, 4.0);
    st.nImages = 2;
    st.bPerInstance = true;
    const QVector<LimitSheetRow> setRows = buildLimitSheet(makeFlow(), reg(), vecInst, {st}, fnLine);
    REQUIRE(setRows.size() == 1);
    CHECK(seenCellText(setRows[0]).contains(QStringLiteral("图集 2 张 · 测量 6 次")));
    // 只在图集里出现过的逐个项：照样写「张 · 测量 次」
    const QVector<LimitSheetRow> setOnly = buildLimitSheet(makeFlow(), reg(), {}, {st}, {});
    REQUIRE(setOnly.size() == 1);
    CHECK(seenCellText(setOnly[0]).contains(QStringLiteral("图集 2 张 · 测量 6 次")));
    // 最近一条不是逐个的、图集里是逐个的（批跑之后关了逐个检测）：按图集的口径写
    const QVector<LimitSheetRow> mixed = buildLimitSheet(makeFlow(), reg(), {item("斑点.count", "个数")}, {st}, {});
    REQUIRE(mixed.size() == 1);
    CHECK(seenCellText(mixed[0]).contains(QStringLiteral("图集 2 张 · 测量 6 次")));
    // 同来源不同名：两行（只按来源会把「码文比对」「码文正则」并成一行）；图集只配给同名的那一行
    const QVector<LimitSheetRow> twoNames = buildLimitSheet(makeFlow(), reg(), {item("斑点.count", "个数"), item("斑点.count", "个数（复核）")}, {st}, {});
    REQUIRE(twoNames.size() == 2);
    CHECK(twoNames[0].bHasImageSet);
    CHECK_FALSE(twoNames[1].bHasImageSet);
    // 不是逐个的：照旧写「件」
    const QVector<LimitSheetRow> plain = buildLimitSheet(makeFlow(), reg(), {item("斑点.count", "个数")}, {}, fnLine);
    REQUIRE(plain.size() == 1);
    CHECK_FALSE(plain[0].bPerInstance);
    CHECK(seenCellText(plain[0]).contains(QStringLiteral("产线近 3 件")));
}

// 20260928 ZJH ⑤b P7c（R12 / R13）：总表按全部穴位合并（取值已由调用方并好）——逐个的项补件数、几个穴位合计、超限涉及几件
TEST_CASE("⑤b P7c 总表: 逐个的项写「产线近 6 次（2 件 · 3 个穴位合计），1 次超限（涉及 1 件）」；只给值的照旧") {
    QVector<abi::CheckItem> vecInst;
    for (int k = 0; k < 3; ++k) {
        abi::CheckItem ci = item("斑点.count", "个数");
        ci.nInstance = k;
        ci.bCavity = true;
        vecInst << ci;
    }
    const LineValuesFn fnLine = [](const QString&, const QString&) {
        LineValues lv;
        lv.vecValues = {1.0, 2.0, 5.0, 1.0, 2.0, 2.0};   // 件 1 的 3 号穴 5 超限
        lv.vecRecords = {1, 1, 1, 2, 2, 2};
        lv.nCavities = 3;
        return lv;
    };
    QVector<LimitSheetRow> rows = buildLimitSheet(makeFlow(), reg(), vecInst, {}, fnLine);
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].nRecords == 2);
    CHECK(rows[0].nNgRecords == 1);
    CHECK(rows[0].nCavities == 3);
    CHECK(seenCellText(rows[0]).contains(QStringLiteral("产线近 6 次（2 件 · 3 个穴位合计），1 次超限（涉及 1 件）")));
    // 改限后重算：放宽到不超限，涉及几件跟着清零
    rows[0].dMax = 10.0;
    recomputeSeen(rows[0]);
    CHECK(rows[0].nNgRecords == 0);
    CHECK_FALSE(seenCellText(rows[0]).contains(QStringLiteral("涉及")));
    // 不是逐个的项：给了记录号也不数件（一件一个样本，「件」就是件）
    const QVector<LimitSheetRow> plain = buildLimitSheet(makeFlow(), reg(), {item("斑点.count", "个数")}, {}, fnLine);
    REQUIRE(plain.size() == 1);
    CHECK(plain[0].nRecords == 0);
    CHECK(plain[0].nNgRecords == 0);
    CHECK(seenCellText(plain[0]).contains(QStringLiteral("产线近 6 件（3 个穴位合计），1 件超限")));
    CHECK_FALSE(seenCellText(plain[0]).contains(QStringLiteral("涉及")));
}

// 20261027 ZJH A1-a1c（设计 2026-10-27-quartz-a1-ai-ocr-design.md 裁定 A1-8）：AI 类节点不列阈值行，节点第一次出现处一行「自带判定（阈值在工具里）」，没有键、实测写「—」；别的节点照旧
TEST_CASE("A1-a1c limit sheet: an AI node gets one self-judged row instead of its threshold rows; classic OCR keeps its rows; other nodes are listed as before") {
    Flow f = makeFlow();
    FlowNode cls; cls.strName = "分类"; cls.strType = "DlClassify";
    FlowNode ocr; ocr.strName = "读字"; ocr.strType = "Ocr";                                       // 20261027 ZJH 传统字体（没写 engine）
    FlowNode deep; deep.strName = "深读"; deep.strType = "Ocr"; deep.params.set("engine", QStringLiteral("deep"));
    FlowNode seg; seg.strName = "分割"; seg.strType = "DlSegment";                                  // 20261027 ZJH 只在图集统计里出现
    f.nodes << cls << ocr << deep << seg;
    const QVector<LimitSheetRow> rows = buildLimitSheet(f, reg(), {item("分类.confidence", "置信度"), item("分类.class", "类别"), item("斑点.count", "个数"),
                                                                   item("读字.charCount", "字符数"), item("深读.charCount", "字符数")},
                                                        {stats("深读.confidence", 3, 0.6, 0.9), stats("分割.area", 4, 10.0, 20.0)}, {});
    REQUIRE(rows.size() == 5);
    CHECK(rows.at(0).strNode == QStringLiteral("分类"));
    CHECK(rows.at(0).bSelfJudged);
    CHECK(rows.at(0).strItem.contains(QStringLiteral("自带判定")));
    CHECK_FALSE(rows.at(0).keys.found());
    CHECK(seenCellText(rows.at(0)) == QStringLiteral("—"));
    CHECK(rows.at(1).strNode == QStringLiteral("斑点"));
    CHECK_FALSE(rows.at(1).bSelfJudged);
    CHECK(rows.at(1).keys.strMaxKey == QStringLiteral("countMax"));
    CHECK(rows.at(2).strNode == QStringLiteral("读字"));   // 20261027 ZJH 评审重要 2：传统 OCR 的字符数照旧能改
    CHECK_FALSE(rows.at(2).bSelfJudged);
    CHECK(rows.at(2).keys.strMinKey == QStringLiteral("charCountMin"));
    CHECK(rows.at(3).strNode == QStringLiteral("深读"));
    CHECK(rows.at(3).bSelfJudged);
    CHECK(rows.at(3).seen == LimitSheetRow::Seen::None);   // 20261027 ZJH 图集里有它的置信度，说明行也不配实测
    CHECK(rows.at(4).strNode == QStringLiteral("分割"));
    CHECK(rows.at(4).bSelfJudged);
}
