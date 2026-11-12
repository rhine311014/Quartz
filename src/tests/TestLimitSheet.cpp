// 20260925 ZJH B8：判定上下限总表的纯逻辑——行从检查项与图集来、只列判定档的键、现值读方案（缺键按规格缺省）、
// 实测图集优先产线其次、越限判断、格子文字与输入解析（不给人看哨兵）
#include <doctest/doctest.h>
#include "LimitSheet.h"
#include "PluginHost.h"
#include "ToolRegistry.h"

#include <QCoreApplication>

#include <cmath>    // 20261104 ZJH P3d：isnan / sqrt
#include <limits>   // 20261104 ZJH P3d：NaN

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
    // 20261112 ZJH 走查修复二项 2：最近一次里有这一项的实测（item() 缺省值 0）、没有图集和产线：实测列写试跑值（不再写「未运行」）；「未运行」见下面新用例
    CHECK(r.seen == LimitSheetRow::Seen::Trial);
    CHECK(seenCellText(r).contains(QStringLiteral("试跑")));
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

// 20261104 ZJH P3d（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P3「判定」：表加「判定」列）：
// 判定列认最近一次的检查项——有实测都合格 = OK、有一个不合格 = NG、这一轮没有这一项或值不是有限数 = 缺值；AI 说明行不判
TEST_CASE("P3d limit sheet verdict column: OK when the latest run passed the item, NG when one failed, missing when the latest run has no finite value for it, none for an AI note row") {
    const double dNaN = std::numeric_limits<double>::quiet_NaN();   // 20261104 ZJH 没量出来
    abi::CheckItem ok = item("斑点.count", "个数");   // 20261104 ZJH 合格的一项
    ok.dValue = 2.0;
    ok.bOk = true;
    QVector<LimitSheetRow> rows = buildLimitSheet(makeFlow(), reg(), {ok}, {}, {});
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].latest == LatestVerdict::Ok);
    CHECK(rows[0].dLatest == doctest::Approx(2.0));
    CHECK(latestVerdictText(rows[0].latest) == QStringLiteral("OK"));
    abi::CheckItem ng = ok;   // 20261104 ZJH 不合格
    ng.dValue = 5.0;
    ng.bOk = false;
    rows = buildLimitSheet(makeFlow(), reg(), {ng}, {}, {});
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].latest == LatestVerdict::Ng);
    CHECK(latestVerdictText(rows[0].latest) == QStringLiteral("NG"));
    abi::CheckItem nan = ok;   // 20261104 ZJH 量不出来（NaN，判不合格）
    nan.dValue = dNaN;
    nan.bOk = false;
    rows = buildLimitSheet(makeFlow(), reg(), {nan}, {}, {});
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].latest == LatestVerdict::Missing);
    CHECK(std::isnan(rows[0].dLatest));
    CHECK(latestVerdictText(rows[0].latest) == QStringLiteral("缺值"));
    // 20261104 ZJH 逐个检测：两个都过 = OK；一个过一个不过 = NG；一个过一个没量 = 缺值；一个没量一个不过 = NG（量到的不过压过缺值）
    abi::CheckItem a = ok, b = ok;
    a.nInstance = 0;
    b.nInstance = 1;
    CHECK(latestVerdictOf(QStringLiteral("斑点"), QStringLiteral("斑点.count"), QStringLiteral("个数"), {a, b}) == LatestVerdict::Ok);
    b.bOk = false;
    CHECK(latestVerdictOf(QStringLiteral("斑点"), QStringLiteral("斑点.count"), QStringLiteral("个数"), {a, b}) == LatestVerdict::Ng);
    b.dValue = dNaN;
    CHECK(latestVerdictOf(QStringLiteral("斑点"), QStringLiteral("斑点.count"), QStringLiteral("个数"), {a, b}) == LatestVerdict::Missing);
    a.bOk = false;
    a.dValue = 9.0;
    double dSeen = 0.0;
    CHECK(latestVerdictOf(QStringLiteral("斑点"), QStringLiteral("斑点.count"), QStringLiteral("个数"), {b, a}, &dSeen) == LatestVerdict::Ng);
    CHECK(dSeen == doctest::Approx(9.0));   // 20261104 ZJH 第一个有限值
    // 20261104 ZJH 算子留空节点名：从来源拆；同来源不同名不算这一项
    abi::CheckItem bare = ok;
    bare.strNode.clear();
    CHECK(latestVerdictOf(QStringLiteral("斑点"), QStringLiteral("斑点.count"), QStringLiteral("个数"), {bare}) == LatestVerdict::Ok);
    CHECK(latestVerdictOf(QStringLiteral("斑点"), QStringLiteral("斑点.count"), QStringLiteral("个数（复核）"), {bare}) == LatestVerdict::Missing);
    // 20261104 ZJH 只在图集里出现过、最近一次没有：缺值
    rows = buildLimitSheet(makeFlow(), reg(), {}, {stats("斑点.count", 5, 1.0, 2.0)}, {});
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].latest == LatestVerdict::Missing);
    // 20261104 ZJH AI 工具的说明行：不判，写「—」
    Flow f = makeFlow();
    FlowNode cls;
    cls.strName = "分类";
    cls.strType = "DlClassify";
    f.nodes << cls;
    abi::CheckItem conf = item("分类.confidence", "置信度");
    conf.dValue = 0.9;
    conf.bOk = true;
    rows = buildLimitSheet(f, reg(), {conf}, {}, {});
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].bSelfJudged);
    CHECK(rows[0].latest == LatestVerdict::None);
    CHECK(latestVerdictText(rows[0].latest) == QStringLiteral("—"));
}

// 20261104 ZJH P3d「按最近 20 件定上下限」：取产线快照里最近 20 件（给了记录号按记录号数件：穴位合并的序列、逐个检测的多值都按件），
// 不够按有的算、一件没有交 0；页上的说法；建议值与「全部按图集」同一套算法（proposeLimits）；有图集的行也留着产线快照（按最近 N 件要用）
TEST_CASE("P3d recent pieces: the last 20 pieces of the line snapshot (by record number when given), fewer when there are fewer, none when empty; the page note; the proposal is the image-set algorithm") {
    LimitSheetRow row;   // 20261104 ZJH 只带产线快照的一行
    for (int i = 1; i <= 25; ++i) row.vecLine << static_cast<double>(i);   // 20261104 ZJH 25 件：1..25（不给记录号：一个值一件）
    int nPieces = -1;
    ItemStats st = recentLineStats(row, kRecentPieces, &nPieces);
    CHECK(nPieces == 20);
    CHECK(st.n == 20);
    CHECK(st.dMin == doctest::Approx(6.0));    // 20261104 ZJH 最近 20 件 = 6..25
    CHECK(st.dMax == doctest::Approx(25.0));
    CHECK(st.dMean == doctest::Approx(15.5));
    CHECK(st.dSigma == doctest::Approx(std::sqrt(399.0 / 12.0)));   // 20261104 ZJH 20 个连续整数的总体标准差
    row.vecLine = {40.0, 41.0, 42.0, 43.0, 44.0};   // 20261104 ZJH 只有 5 件
    st = recentLineStats(row, kRecentPieces, &nPieces);
    CHECK(nPieces == 5);
    CHECK(st.n == 5);
    CHECK(st.dMin == doctest::Approx(40.0));
    CHECK(st.dMax == doctest::Approx(44.0));
    const LimitProposal prop = proposeLimits(st, 10.0, 2);   // 20261104 ZJH 同「全部按图集」：极差 4 × 10% 放宽
    CHECK(prop.dMin == doctest::Approx(39.6));
    CHECK(prop.dMax == doctest::Approx(44.4));
    row.vecLine = {40.0, std::numeric_limits<double>::quiet_NaN(), 44.0};   // 20261104 ZJH 非有限值不算
    st = recentLineStats(row, kRecentPieces, &nPieces);
    CHECK(nPieces == 2);
    CHECK(st.n == 2);
    // 20261104 ZJH 逐个检测（一件 3 个值）：最近 2 件 = 记录 2、3 的全部值
    row.vecLine = {1.0, 2.0, 5.0, 1.0, 2.0, 2.0, 9.0, 9.0, 9.0};
    row.vecLineRecords = {1, 1, 1, 2, 2, 2, 3, 3, 3};
    st = recentLineStats(row, 2, &nPieces);
    CHECK(nPieces == 2);
    CHECK(st.n == 6);
    CHECK(st.dMin == doctest::Approx(1.0));
    CHECK(st.dMax == doctest::Approx(9.0));
    // 20261104 ZJH 穴位合并（各穴一条序列接起来：穴 0 的记录 1..3，再穴 1 的记录 1..3）：最近 2 件 = 两个穴里记录 2、3 的值，不是最后 2 个值
    row.vecLine = {10.0, 11.0, 12.0, 20.0, 21.0, 22.0};
    row.vecLineRecords = {1, 2, 3, 1, 2, 3};
    st = recentLineStats(row, 2, &nPieces);
    CHECK(nPieces == 2);
    CHECK(st.n == 4);
    CHECK(st.dMin == doctest::Approx(11.0));
    CHECK(st.dMax == doctest::Approx(22.0));
    // 20261104 ZJH 一件都没有
    row.vecLine.clear();
    row.vecLineRecords.clear();
    st = recentLineStats(row, kRecentPieces, &nPieces);
    CHECK(nPieces == 0);
    CHECK(st.n == 0);
    // 20261104 ZJH 页上那一句
    CHECK(recentPiecesNote(0, 0, kRecentPieces).isEmpty());
    CHECK(recentPiecesNote(20, 20, kRecentPieces).isEmpty());
    CHECK(recentPiecesNote(5, 5, kRecentPieces) == QStringLiteral("只有 5 件，按这 5 件算"));
    CHECK(recentPiecesNote(3, 20, kRecentPieces) == QStringLiteral("有的项只有 3 件，按各自有的算"));
    // 20261104 ZJH 有图集的行：实测格照旧按图集，但产线快照也留在行里（按最近 N 件要用）
    const LineValuesFn fnLine = [](const QString&, const QString&) { return QVector<double>{1.0, 2.0, 5.0}; };
    const QVector<LimitSheetRow> rows = buildLimitSheet(makeFlow(), reg(), {item("斑点.count", "个数")}, {stats("斑点.count", 20, 2.0, 4.0)}, fnLine);
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].seen == LimitSheetRow::Seen::ImageSet);
    CHECK(rows[0].vecLine.size() == 3);
}

// 20261104 ZJH P3 评审第 11 条：判定节点的项（来源「节点.ruleNValue」）限值在 ruleNMin / ruleNMax、计算节点的在 rules 原文——
// 总表原来用 limitKeysFor（只认 `<字段>Min/Max` 与裸 min/max）：两种都不列。改走 limitKeysOf：判定节点两条规则 → 两行、键与现值对得上；
// 计算节点每条规则一行（键是 rules、现值从原文里取：没写的一边不限）；判定节点的 ok / items 之类不是规则值的不列
TEST_CASE("P3fix limit sheet: a Judge tool's two rules make two rows (ruleNMin / ruleNMax, solution values); a Calc tool's rules are rows with limits from the rules text") {
    Flow f;   // 20261104 ZJH 判定 + 计算两个节点
    FlowNode judge;   // 20261104 ZJH 判定：两条规则
    judge.strName = QStringLiteral("判定");
    judge.strType = QStringLiteral("Judge");
    judge.params.set(QStringLiteral("rule1Left"), QStringLiteral("卡尺.value"));
    judge.params.set(QStringLiteral("rule1Min"), 1.5);                 // 20261104 ZJH 规则 1：1.5 ~ 9
    judge.params.set(QStringLiteral("rule1Max"), 9.0);
    judge.params.set(QStringLiteral("rule1Name"), QStringLiteral("宽差"));
    judge.params.set(QStringLiteral("rule2Left"), QStringLiteral("卡尺.value"));
    judge.params.set(QStringLiteral("rule2Max"), 20.0);                // 20261104 ZJH 规则 2：只写上限（下限按规格缺省：不限）
    judge.params.set(QStringLiteral("rule2Name"), QStringLiteral("上限"));
    FlowNode calc;    // 20261104 ZJH 计算：两条规则（第二条只有上限）
    calc.strName = QStringLiteral("计算");
    calc.strType = QStringLiteral("Calc");
    calc.params.set(QStringLiteral("rules"), QString::fromUtf8(R"js([{"name": "间距", "expr": "1", "min": 0.5, "max": 4.5}, {"name": "偏移", "expr": "2", "max": 1}])js"));
    f.nodes = {judge, calc};
    // 20261104 ZJH 最近一次：判定两项（第二项超了）、判定节点的 ok（不是规则值）、计算两项
    QVector<abi::CheckItem> vecLatest;
    auto fnItem = [](const QString& strNode, const QString& strName, const QString& strField, double dValue, bool bOk) {
        abi::CheckItem ci;                                       // 20261104 ZJH 一项
        ci.strNode = strNode;
        ci.strName = strName;
        ci.strSource = strNode + QLatin1Char('.') + strField;
        ci.dValue = dValue;
        ci.bOk = bOk;
        return ci;
    };
    vecLatest << fnItem(QStringLiteral("判定"), QStringLiteral("宽差"), QStringLiteral("rule1Value"), 5.0, true)
              << fnItem(QStringLiteral("判定"), QStringLiteral("上限"), QStringLiteral("rule2Value"), 25.0, false)
              << fnItem(QStringLiteral("判定"), QStringLiteral("通过"), QStringLiteral("ok"), 0.0, false)
              << fnItem(QStringLiteral("计算"), QStringLiteral("间距"), QStringLiteral("value1"), 3.0, true)
              << fnItem(QStringLiteral("计算"), QStringLiteral("偏移"), QStringLiteral("value2"), 2.0, false);
    const QVector<LimitSheetRow> rows = buildLimitSheet(f, reg(), vecLatest, {}, {});
    REQUIRE(rows.size() == 4);   // 20261104 ZJH 判定两条 + 计算两条（判定的 ok 不列）
    // 20261104 ZJH 判定规则 1：键 rule1Min / rule1Max，现值 1.5 / 9，小数位跟规格（3）
    CHECK(rows[0].strNode == QStringLiteral("判定"));
    CHECK(rows[0].strItem == QStringLiteral("宽差"));
    CHECK(rows[0].keys.strMinKey == QStringLiteral("rule1Min"));
    CHECK(rows[0].keys.strMaxKey == QStringLiteral("rule1Max"));
    CHECK_FALSE(rows[0].keys.isRule());
    CHECK(rows[0].dMin == doctest::Approx(1.5));
    CHECK(rows[0].dMax == doctest::Approx(9.0));
    CHECK(rows[0].nDecimals == 3);
    CHECK(rows[0].latest == LatestVerdict::Ok);
    // 20261104 ZJH 判定规则 2：只写了上限——下限是规格缺省（不限）、判定列 NG
    CHECK(rows[1].keys.strMinKey == QStringLiteral("rule2Min"));
    CHECK(rows[1].keys.strMaxKey == QStringLiteral("rule2Max"));
    CHECK(abi::CheckItem::unlimited(rows[1].dMin));
    CHECK(rows[1].dMax == doctest::Approx(20.0));
    CHECK(rows[1].latest == LatestVerdict::Ng);
    // 20261104 ZJH 计算「间距」：键是 rules（规则项），现值从原文取 0.5 / 4.5、4 位小数（同改限小窗）
    CHECK(rows[2].strNode == QStringLiteral("计算"));
    CHECK(rows[2].keys.isRule());
    CHECK(rows[2].keys.strRuleItem == QStringLiteral("间距"));
    CHECK(rows[2].keys.strMinKey == QStringLiteral("rules"));
    CHECK(rows[2].dMin == doctest::Approx(0.5));
    CHECK(rows[2].dMax == doctest::Approx(4.5));
    CHECK(rows[2].nDecimals == 4);
    // 20261104 ZJH 计算「偏移」：只写了上限——下限不限
    CHECK(rows[3].keys.strRuleItem == QStringLiteral("偏移"));
    CHECK(abi::CheckItem::unlimited(rows[3].dMin));
    CHECK(rows[3].dMax == doctest::Approx(1.0));
    CHECK(rows[3].latest == LatestVerdict::Ng);
    // 20261104 ZJH 取键本身：判定节点的规则值认槽号；不是规则值的字段（ok）不认
    const LimitKeys k3 = limitKeysOf(QStringLiteral("Judge"), reg().paramSpecs(QStringLiteral("Judge")), QStringLiteral("判定.rule3Value"), QStringLiteral("x"));
    CHECK(k3.strMinKey == QStringLiteral("rule3Min"));
    CHECK(k3.strMaxKey == QStringLiteral("rule3Max"));
    CHECK_FALSE(limitKeysOf(QStringLiteral("Judge"), reg().paramSpecs(QStringLiteral("Judge")), QStringLiteral("判定.ok"), QStringLiteral("通过")).found());
    // 20261104 ZJH 计算节点的原文里没有这一条（改名了）：不列
    const QVector<abi::CheckItem> vecGone{fnItem(QStringLiteral("计算"), QStringLiteral("没有这条"), QStringLiteral("value3"), 1.0, true)};
    CHECK(buildLimitSheet(f, reg(), vecGone, {}, {}).isEmpty());
}

// 20261104 ZJH P3 评审第 4 条：步骤条「判定」那一步与总表判定列同一个口径——判定列 NG 才算没过，缺值另计（不算没过），AI 说明行不算一项
TEST_CASE("P3fix limit counts: an NG row is not passed, a missing row is counted apart, an AI note row is not an item") {
    QVector<LimitSheetRow> rows(4);   // 20261104 ZJH 四行：NG、缺值、OK、AI 说明
    rows[0].latest = LatestVerdict::Ng;
    rows[1].latest = LatestVerdict::Missing;
    rows[2].latest = LatestVerdict::Ok;
    rows[3].bSelfJudged = true;
    rows[3].latest = LatestVerdict::None;
    int nRows = -1, nFails = -1, nMissing = -1;
    limitSheetCounts(rows, &nRows, &nFails, &nMissing);
    CHECK(nRows == 3);
    CHECK(nFails == 1);
    CHECK(nMissing == 1);
    limitSheetCounts(rows, nullptr, nullptr, nullptr);   // 20261104 ZJH 指针可空
}

// 20261104 ZJH P3 评审第 6 条：最近几件建表时数一次存进行里（按钮刷新不再逐行排序）——与 recentLineStats 交回的件数一致；快照里数好的直接用
TEST_CASE("P3fix recent piece count: same number as recentLineStats, counted once when the sheet is built, a snapshot's count is taken as is") {
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    const QVector<double> vecVals{1.0, 2.0, dNaN, 3.0, 4.0};    // 20261104 ZJH 记录 1 两个值、记录 2 只有 NaN、记录 3、4 各一个
    const QVector<quint64> vecRecs{1, 1, 2, 3, 4};
    CHECK(recentPieceCount(vecVals, vecRecs, kRecentPieces) == 3);   // 20261104 ZJH 不同记录号、有有限值的：1、3、4
    CHECK(recentPieceCount(vecVals, vecRecs, 2) == 2);              // 20261104 ZJH 封顶
    CHECK(recentPieceCount(vecVals, {}, kRecentPieces) == 4);       // 20261104 ZJH 不给记录号：一个有限值一件
    CHECK(recentPieceCount(vecVals, {}, 0) == 0);                   // 20261104 ZJH 不要件
    LimitSheetRow probe;   // 20261104 ZJH 同 recentLineStats 交回的件数
    probe.vecLine = vecVals;
    probe.vecLineRecords = vecRecs;
    int nStats = -1;
    recentLineStats(probe, kRecentPieces, &nStats);
    CHECK(nStats == 3);
    // 20261104 ZJH 建表：没数过的快照现数一次存进行里；快照里数好的（宿主取快照时数的）原样用
    const LineValues lv(QVector<double>{1.0, 2.0, 5.0});
    const QVector<LimitSheetRow> rowsA = buildLimitSheet(makeFlow(), reg(), {item("斑点.count", "个数")}, {}, [lv](const QString&, const QString&) { return lv; });
    REQUIRE(rowsA.size() == 1);
    CHECK(rowsA[0].nRecentPieces == 3);
    LineValues lvCounted = lv;
    lvCounted.nRecentPieces = 7;   // 20261104 ZJH 宿主数好的
    const QVector<LimitSheetRow> rowsB = buildLimitSheet(makeFlow(), reg(), {item("斑点.count", "个数")}, {}, [lvCounted](const QString&, const QString&) { return lvCounted; });
    REQUIRE(rowsB.size() == 1);
    CHECK(rowsB[0].nRecentPieces == 7);
    const QVector<LimitSheetRow> rowsC = buildLimitSheet(makeFlow(), reg(), {item("斑点.count", "个数")}, {}, {});   // 20261104 ZJH 没有产线数据：0 件
    REQUIRE(rowsC.size() == 1);
    CHECK(rowsC[0].nRecentPieces == 0);
}

// 20261111 ZJH S4a（节点设置窗口退役：判定页每行「±」搬进总表）：基准 = 最近一次该项有限实测的中位数（单个 = 那个值、逐个检测奇数取正中偶数取中间两个平均、没有 = NaN）；
// 按 ±公差 换算与窗口同一个 toleranceRange（缺省 ±2%、绝对值、负公差取绝对值、小数位跟该项 nDecimals、计算规则项 4 位）；单边限保留另一边；定不了的行说原因
TEST_CASE("S4a tolerance: the base is the median of the latest finite values; limits equal toleranceRange (percent, absolute, negative, decimals, rule item 4 digits); one-sided rows keep the other side; unavailable rows say why") {
    const double dNaN = std::numeric_limits<double>::quiet_NaN();   // 20261111 ZJH 没量到
    // 20261111 ZJH 基准：单个值
    abi::CheckItem ciOne = item("斑点.count", "个数");   // 20261111 ZJH 单个检查项
    ciOne.dValue = 80.3;
    QVector<LimitSheetRow> rows = buildLimitSheet(makeFlow(), reg(), {ciOne}, {}, {});
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].dTolBase == doctest::Approx(80.3));
    // 20261111 ZJH 基准：这一项没有有限实测（NaN）→ NaN，入口不可用并说原因
    abi::CheckItem ciNan = ciOne;
    ciNan.dValue = dNaN;
    rows = buildLimitSheet(makeFlow(), reg(), {ciNan}, {}, {});
    REQUIRE(rows.size() == 1);
    CHECK(std::isnan(rows[0].dTolBase));
    CHECK(toleranceUnavailableWhy(rows[0]).contains(QStringLiteral("没有实测值")));
    double dMin = 0.0, dMax = 0.0;   // 20261111 ZJH 换算结果
    CHECK_FALSE(toleranceLimitsFor(rows[0], 2.0, true, &dMin, &dMax));
    // 20261111 ZJH 基准：只有图集统计、最近一次里没有这一项 → 也是 NaN
    rows = buildLimitSheet(makeFlow(), reg(), {}, {stats("斑点.count", 20, 2.0, 4.0)}, {});
    REQUIRE(rows.size() == 1);
    CHECK(std::isnan(rows[0].dTolBase));
    // 20261111 ZJH 基准：逐个检测 N 个值取中位数（奇数：正中；NaN 不算）
    auto fnInst = [&](std::initializer_list<double> lstVals) {
        QVector<abi::CheckItem> vecItems;   // 20261111 ZJH 同名同源的几条（逐个检测）
        int nIdx = 0;                       // 20261111 ZJH 第几个
        for (double d : lstVals) {          // 20261111 ZJH 逐值造一条
            abi::CheckItem ci = ciOne;
            ci.dValue = d;
            ci.nInstance = nIdx++;
            vecItems << ci;
        }
        return buildLimitSheet(makeFlow(), reg(), vecItems, {}, {});
    };
    rows = fnInst({20.0, 10.0, dNaN, 12.0});
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].dTolBase == doctest::Approx(12.0));   // 20261111 ZJH 10 12 20 的中位数
    rows = fnInst({14.0, 10.0});
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].dTolBase == doctest::Approx(12.0));   // 20261111 ZJH 偶数个：中间两个的平均
    // 20261111 ZJH 换算：缺省 ±2% 与 toleranceRange 逐位相等（小数位 = 该项 nDecimals）
    LimitSheetRow r;
    r.keys.strMinKey = QStringLiteral("min");
    r.keys.strMaxKey = QStringLiteral("max");
    r.nDecimals = 1;
    r.dTolBase = 80.3;
    REQUIRE(toleranceLimitsFor(r, 2.0, true, &dMin, &dMax));
    const ToleranceRange want = toleranceRange(80.3, 2.0, true, 1);
    CHECK(dMin == want.dMin);
    CHECK(dMax == want.dMax);
    CHECK(dMin == doctest::Approx(78.7));
    CHECK(dMax == doctest::Approx(81.9));
    // 20261111 ZJH 绝对模式
    r.nDecimals = 2;
    r.dTolBase = 100.0;
    REQUIRE(toleranceLimitsFor(r, 0.5, false, &dMin, &dMax));
    CHECK(dMin == doctest::Approx(99.5));
    CHECK(dMax == doctest::Approx(100.5));
    // 20261111 ZJH 负公差取绝对值
    REQUIRE(toleranceLimitsFor(r, -2.0, false, &dMin, &dMax));
    CHECK(dMin == doctest::Approx(98.0));
    CHECK(dMax == doctest::Approx(102.0));
    // 20261111 ZJH 小数位：0 位取整、3 位保留
    r.nDecimals = 0;
    r.dTolBase = 10.4;
    REQUIRE(toleranceLimitsFor(r, 0.3, false, &dMin, &dMax));
    CHECK(dMin == doctest::Approx(10.0));
    CHECK(dMax == doctest::Approx(11.0));
    r.nDecimals = 3;
    REQUIRE(toleranceLimitsFor(r, 1.0 / 3.0, false, &dMin, &dMax));
    CHECK(dMin == doctest::Approx(10.067));
    CHECK(dMax == doctest::Approx(10.733));
    // 20261111 ZJH 单边限：只有上限键的行，下限保留行里的现值（不写）
    LimitSheetRow rOne;
    rOne.keys.strMaxKey = QStringLiteral("max");
    rOne.dMin = -1e9;
    rOne.dMax = 9.0;
    rOne.nDecimals = 2;
    rOne.dTolBase = 5.0;
    REQUIRE(toleranceLimitsFor(rOne, 10.0, true, &dMin, &dMax));
    CHECK(dMin == -1e9);
    CHECK(dMax == doctest::Approx(5.5));
    // 20261111 ZJH 说明行 / 没有键：说「没有可改的判定限参数」
    LimitSheetRow rSelf;
    rSelf.bSelfJudged = true;
    rSelf.dTolBase = 5.0;
    CHECK(toleranceUnavailableWhy(rSelf).contains(QStringLiteral("没有可改的判定限参数")));
    LimitSheetRow rNoKey;
    rNoKey.dTolBase = 5.0;
    CHECK(toleranceUnavailableWhy(rNoKey).contains(QStringLiteral("没有可改的判定限参数")));
    CHECK_FALSE(toleranceLimitsFor(rNoKey, 2.0, true, &dMin, &dMax));
    // 20261111 ZJH 计算规则项：4 位小数、两边都有键（rules）、基准取这一条规则的实测
    Flow f;
    FlowNode calc;
    calc.strName = QStringLiteral("计算");
    calc.strType = QStringLiteral("Calc");
    calc.params.set(QStringLiteral("rules"), QString::fromUtf8(R"js([{"name": "间距", "expr": "1", "min": 0.5, "max": 4.5}])js"));
    f.nodes = {calc};
    abi::CheckItem ciCalc;
    ciCalc.strNode = QStringLiteral("计算");
    ciCalc.strName = QStringLiteral("间距");
    ciCalc.strSource = QStringLiteral("计算.value1");
    ciCalc.dValue = 3.0;
    ciCalc.bOk = true;
    rows = buildLimitSheet(f, reg(), {ciCalc}, {}, {});
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].keys.isRule());
    CHECK(rows[0].dTolBase == doctest::Approx(3.0));
    REQUIRE(toleranceLimitsFor(rows[0], 2.0, true, &dMin, &dMax));
    const ToleranceRange wantCalc = toleranceRange(3.0, 2.0, true, 4);
    CHECK(dMin == wantCalc.dMin);
    CHECK(dMax == wantCalc.dMax);
    CHECK(dMin == doctest::Approx(2.94));
    CHECK(dMax == doctest::Approx(3.06));
}

// 20261111 ZJH S4 评审修复 S6：百分比且基准≈0 → 上下限都落在 0（点公差）：拒绝并提示改用绝对值；小数位把带宽压没（上下限取整后相等而公差 > 0）：拒绝并说明；
// 公差为 0（用户就要点公差）与绝对模式照常
TEST_CASE("S4fix S6 tolerance: a percent tolerance on a base near zero, and a band squashed to nothing by the decimals, are refused with a reason; zero tolerance and absolute mode still work") {
    LimitSheetRow r;   // 20261111 ZJH 两边都有键的一行
    r.keys.strMinKey = QStringLiteral("min");
    r.keys.strMaxKey = QStringLiteral("max");
    r.nDecimals = 2;
    r.dTolBase = 0.0;   // 20261111 ZJH 基准 0
    double dMin = 0.0, dMax = 0.0;
    QString strWhy;
    CHECK_FALSE(toleranceLimitsFor(r, 2.0, true, &dMin, &dMax, &strWhy));   // 20261111 ZJH 百分比 × 0 = 0 带宽
    CHECK(strWhy.contains(QStringLiteral("绝对值")));
    CHECK(strWhy.contains(QStringLiteral("接近 0")));   // 20261111 ZJH 说的是基准≈0（不是带宽被小数位压没那一句）
    r.dTolBase = 1e-12;   // 20261111 ZJH 接近 0 也算
    strWhy.clear();
    CHECK_FALSE(toleranceLimitsFor(r, 2.0, true, &dMin, &dMax, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("绝对值")));
    r.dTolBase = 0.0;
    CHECK(toleranceLimitsFor(r, 0.5, false, &dMin, &dMax, &strWhy));   // 20261111 ZJH 绝对模式基准 0 没问题
    CHECK(dMin == doctest::Approx(-0.5));
    CHECK(dMax == doctest::Approx(0.5));
    r.nDecimals = 0;   // 20261111 ZJH 0 位小数：10 的 ±1% = 9.9 / 10.1 取整后都是 10
    r.dTolBase = 10.0;
    strWhy.clear();
    CHECK_FALSE(toleranceLimitsFor(r, 1.0, true, &dMin, &dMax, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("位小数")));
    CHECK(toleranceLimitsFor(r, 0.0, false, &dMin, &dMax, &strWhy));   // 20261111 ZJH 公差 0：用户要的就是点公差，放行
    CHECK(dMin == doctest::Approx(10.0));
    CHECK(dMax == doctest::Approx(10.0));
    CHECK(toleranceLimitsFor(r, 5.0, true, &dMin, &dMax, &strWhy));   // 20261111 ZJH 5% = 9.5 / 10.5 → 10 / 11（取整后不等）：放行
}

// 20261111 ZJH S4 评审修复 S2 / 第 12 条：基准取自几个值（逐个检测的项对话框写「N 个的中位数」）；latestVerdictOf 的中位数排除无穷值
TEST_CASE("S4fix S2 / 12: the base counts the finite latest values it came from; infinite values are excluded from the median") {
    const double dInf = std::numeric_limits<double>::infinity();   // 20261111 ZJH 无穷（没量出来的另一种写法）
    QVector<abi::CheckItem> vecItems;   // 20261111 ZJH 同名同源三条：inf、4、6
    for (double d : {dInf, 4.0, 6.0}) {
        abi::CheckItem ci = item("斑点.count", "个数");
        ci.dValue = d;
        vecItems << ci;
    }
    double dMedian = 0.0;
    latestVerdictOf(QStringLiteral("斑点"), QStringLiteral("斑点.count"), QStringLiteral("个数"), vecItems, nullptr, &dMedian);
    CHECK(dMedian == doctest::Approx(5.0));   // 20261111 ZJH 无穷不算：4 和 6 的中位数
    QVector<LimitSheetRow> rows = buildLimitSheet(makeFlow(), reg(), vecItems, {}, {});
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].dTolBase == doctest::Approx(5.0));
    CHECK(rows[0].nTolCount == 2);   // 20261111 ZJH 基准取自 2 个有限值
    abi::CheckItem ciInf = item("斑点.count", "个数");
    ciInf.dValue = dInf;
    rows = buildLimitSheet(makeFlow(), reg(), {ciInf}, {}, {});
    REQUIRE(rows.size() == 1);
    CHECK(std::isnan(rows[0].dTolBase));   // 20261111 ZJH 只有无穷：没有基准
    CHECK(rows[0].nTolCount == 0);
}

// 20261112 ZJH 走查修复二项 2：实测列三种来源的优先级与文字——图集 > 产线近期 > 最近一次试跑值 > 未运行
TEST_CASE("walkfix2 总表: 没有图集也没有产线时实测列写最近一次试跑的值（与判定列同一个数），带「试跑」字样；有图集 / 产线时不变；试跑也没有才写未运行") {
    abi::CheckItem ciTrial = item("斑点.count", "个数");   // 20261112 ZJH 试跑量到了 2（上限 3：合格）
    ciTrial.dValue = 2.0;
    ciTrial.bOk = true;
    // 20261112 ZJH ① 只有试跑值：Trial、文字带「试跑」与那个数、没越限
    const QVector<LimitSheetRow> trial = buildLimitSheet(makeFlow(), reg(), {ciTrial}, {}, {});
    REQUIRE(trial.size() == 1);
    CHECK(trial[0].seen == LimitSheetRow::Seen::Trial);
    CHECK(trial[0].n == 1);
    CHECK(trial[0].dSeenMin == doctest::Approx(2.0));
    CHECK(trial[0].dSeenMax == doctest::Approx(2.0));
    CHECK(trial[0].dLatest == doctest::Approx(2.0));       // 判定列 / 悬停用的数
    CHECK(trial[0].dTolBase == doctest::Approx(2.0));      // ± 公差对话框「当前值」用的数
    CHECK(seenCellText(trial[0]) == QStringLiteral("2 · 试跑"));
    CHECK_FALSE(trial[0].bOutside);
    // 20261112 ZJH ② 试跑值越出现限值（上限 3）：标越限，文字补一句
    abi::CheckItem ciBad = ciTrial;
    ciBad.dValue = 5.0;
    ciBad.bOk = false;
    const QVector<LimitSheetRow> bad = buildLimitSheet(makeFlow(), reg(), {ciBad}, {}, {});
    REQUIRE(bad.size() == 1);
    CHECK(bad[0].seen == LimitSheetRow::Seen::Trial);
    CHECK(bad[0].bOutside);
    CHECK(seenCellText(bad[0]).contains(QStringLiteral("试跑")));
    CHECK(seenCellText(bad[0]).contains(QStringLiteral("越限")));
    // 20261112 ZJH ③ 改了限值之后重算：试跑值 2 收紧到上限 1 → 越限（recomputeSeen 保持 Trial）
    LimitSheetRow rTight = trial[0];
    rTight.dMax = 1.0;
    recomputeSeen(rTight);
    CHECK(rTight.seen == LimitSheetRow::Seen::Trial);
    CHECK(rTight.bOutside);
    // 20261112 ZJH ④ 有图集：照旧写图集，不出现「试跑」
    const QVector<LimitSheetRow> withSet = buildLimitSheet(makeFlow(), reg(), {ciTrial}, {stats("斑点.count", 20, 1.0, 2.0)}, {});
    REQUIRE(withSet.size() == 1);
    CHECK(withSet[0].seen == LimitSheetRow::Seen::ImageSet);
    CHECK_FALSE(seenCellText(withSet[0]).contains(QStringLiteral("试跑")));
    // 20261112 ZJH ⑤ 有产线：照旧写产线
    const LineValuesFn fnLine = [](const QString&, const QString&) { return QVector<double>{1.0, 2.0}; };
    const QVector<LimitSheetRow> withLine = buildLimitSheet(makeFlow(), reg(), {ciTrial}, {}, fnLine);
    REQUIRE(withLine.size() == 1);
    CHECK(withLine[0].seen == LimitSheetRow::Seen::Line);
    CHECK_FALSE(seenCellText(withLine[0]).contains(QStringLiteral("试跑")));
    // 20261112 ZJH ⑥ 试跑没量出来（NaN）：没有试跑值 → 未运行
    abi::CheckItem ciMiss = ciTrial;
    ciMiss.dValue = std::numeric_limits<double>::quiet_NaN();
    ciMiss.bOk = false;
    const QVector<LimitSheetRow> miss = buildLimitSheet(makeFlow(), reg(), {ciMiss}, {}, {});
    REQUIRE(miss.size() == 1);
    CHECK(miss[0].seen == LimitSheetRow::Seen::None);
    CHECK(seenCellText(miss[0]) == QStringLiteral("未运行"));
    // 20261112 ZJH ⑦ 什么数据都没有（只靠图集建出来的行去掉图集不可能；用手拼的行）：未运行
    LimitSheetRow rEmpty;
    recomputeSeen(rEmpty);
    CHECK(rEmpty.seen == LimitSheetRow::Seen::None);
    CHECK(seenCellText(rEmpty) == QStringLiteral("未运行"));
}

// 20261112 ZJH 走查修复二评审 I3：逐个检测的多值项（一件几个值）——判定列是「任一个不合格就 NG」，实测列也要按区间判越限（不能只看中位数）
TEST_CASE("walkfix2 review 总表: 逐个检测的试跑值写成最小~最大区间并按区间判越限（3 个值 1 / 2 / 5，上限 3：实测标越限，与判定列 NG 一致），悬停数据是真的") {
    QVector<abi::CheckItem> vecItems;   // 20261112 ZJH 同一项的 3 个值（第 k 个：nInstance = k）
    const double arrV[3] = {1.0, 2.0, 5.0};
    for (int k = 0; k < 3; ++k) {
        abi::CheckItem ci = item("斑点.count", "个数");
        ci.dValue = arrV[k];
        ci.nInstance = k;
        ci.bOk = abi::CheckItem::inRange(ci.dValue, -1e9, 3.0);
        vecItems << ci;
    }
    const QVector<LimitSheetRow> rows = buildLimitSheet(makeFlow(), reg(), vecItems, {}, {});
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].latest == LatestVerdict::Ng);   // 20261112 ZJH 判定列：任一个不合格 = NG
    CHECK(rows[0].seen == LimitSheetRow::Seen::Trial);
    CHECK(rows[0].dSeenMin == doctest::Approx(1.0));   // 20261112 ZJH 悬停用：真实最小
    CHECK(rows[0].dSeenMax == doctest::Approx(5.0));   // 20261112 ZJH 悬停用：真实最大
    CHECK(rows[0].bOutside);                           // 20261112 ZJH 区间越出上限 3：标越限（与判定列一致）
    CHECK(seenCellText(rows[0]).startsWith(QStringLiteral("1~5")));
    CHECK(seenCellText(rows[0]).contains(QStringLiteral("试跑")));
    CHECK(seenCellText(rows[0]).contains(QStringLiteral("3")));   // 20261112 ZJH 说明是本件 3 个
    CHECK(seenCellText(rows[0]).contains(QStringLiteral("越限")));
}

// 20261112 ZJH 走查修复二评审 I4 / B1：「最近一次」检查项的来源（试跑 / 产线最近一件）决定实测列的字样；缺值节点（旧值作废）行写「需重跑」、「± 公差」置灰并说原因
TEST_CASE("walkfix2 review 总表: 来源是产线最近一件时实测列写「产线最近一件」不写「试跑」；缺值节点的行判定「缺值」、实测写「需重跑」、公差说上游改过") {
    abi::CheckItem ci = item("斑点.count", "个数");
    ci.dValue = 2.0;
    ci.bOk = true;
    LatestMeta metaLine;   // 20261112 ZJH 来源：产线最近一件
    metaLine.eSource = LimitSheetRow::LatestSrc::Line;
    const QVector<LimitSheetRow> line = buildLimitSheet(makeFlow(), reg(), {ci}, {}, {}, metaLine);
    REQUIRE(line.size() == 1);
    CHECK(line[0].seen == LimitSheetRow::Seen::LastPiece);
    CHECK(seenCellText(line[0]).contains(QStringLiteral("产线最近一件")));
    CHECK_FALSE(seenCellText(line[0]).contains(QStringLiteral("试跑")));
    LatestMeta metaTrial;   // 20261112 ZJH 来源：试跑
    metaTrial.eSource = LimitSheetRow::LatestSrc::Trial;
    const QVector<LimitSheetRow> trial = buildLimitSheet(makeFlow(), reg(), {ci}, {}, {}, metaTrial);
    REQUIRE(trial.size() == 1);
    CHECK(trial[0].seen == LimitSheetRow::Seen::Trial);
    CHECK(seenCellText(trial[0]).contains(QStringLiteral("试跑")));
    // 20261112 ZJH 缺值节点：值是 NaN（FlowEditController 合并时作废的旧值），meta 里点名
    abi::CheckItem ciVoid = ci;
    ciVoid.dValue = std::numeric_limits<double>::quiet_NaN();
    ciVoid.bOk = false;
    LatestMeta metaVoid;
    metaVoid.eSource = LimitSheetRow::LatestSrc::Trial;
    metaVoid.setNoValueNodes.insert(QStringLiteral("斑点"));
    const QVector<LimitSheetRow> voided = buildLimitSheet(makeFlow(), reg(), {ciVoid}, {}, {}, metaVoid);
    REQUIRE(voided.size() == 1);
    CHECK(voided[0].bNoValue);
    CHECK(voided[0].latest == LatestVerdict::Missing);
    CHECK(voided[0].seen == LimitSheetRow::Seen::None);
    CHECK(seenCellText(voided[0]) == QStringLiteral("需重跑"));
    CHECK(toleranceUnavailableWhy(voided[0]).contains(QStringLiteral("上游改过")));
    CHECK(toleranceUnavailableWhy(voided[0]).contains(QStringLiteral("没跑到它")));   // 20261112 复审建议 2：原因里补「这次没跑到它」
    // 20261112 ZJH 没点名的缺值（单纯没量出来）：仍是「未运行」、公差说没有实测值
    const QVector<LimitSheetRow> plainMiss = buildLimitSheet(makeFlow(), reg(), {ciVoid}, {}, {});
    REQUIRE(plainMiss.size() == 1);
    CHECK_FALSE(plainMiss[0].bNoValue);
    CHECK(seenCellText(plainMiss[0]) == QStringLiteral("未运行"));
}
