// 20261019 ZJH Q14e-T1：数据可视化控件的纯逻辑（设计 docs/superpowers/specs/2026-10-19-quartz-q14e-dataviz-design.md R2 / R3 / R5 / R6）。
// 趋势缓存、表格单元格属性与填格、函数图量程与刻度、拷图
#include <doctest/doctest.h>
#include "DataVizModel.h"   // 被测

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>

#include <cmath>
#include <limits>
#include <string>

using namespace quartz::vision;
using namespace quartz::ui;

namespace {

// 20261019 ZJH 造一项开放结果的值（有效的数值 / 无效）
ExposedValue ev(const char* szNode, const char* szRef, const QVariant& value, bool bValid = true) {
    ExposedValue v;
    v.strName = QString::fromUtf8(szRef);
    v.strNode = QString::fromUtf8(szNode);   // 20261019 ZJH 节点名是中文：按 UTF-8 转（Latin1 会转坏、认不出项）
    v.strRef = QString::fromUtf8(szRef);
    v.value = value;
    v.nFlags = bValid ? (exposeflag::kComputed | exposeflag::kValid) : exposeflag::kComputed;
    return v;
}

// 20261019 ZJH 序列的值写成字（无效写「x」）：失败时看得清
std::string seriesText(const QVector<TrendPoint>& vec) {
    QStringList lst;
    for (const TrendPoint& p : vec) lst << (p.bValid ? QStringLiteral("%1:%2").arg(p.nPartNo).arg(p.dValue) : QStringLiteral("%1:x").arg(p.nPartNo));
    return lst.join(QLatin1Char(' ')).toStdString();
}

}  // namespace

TEST_CASE("Q14e trend store: records only registered items of that station, keeps the newest N, invalid parts are gaps, re-registration drops and trims") {
    ExposeTrendStore store;
    store.setRegistrations({TrendReg{QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("d"), 3},
                            TrendReg{QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("d"), 5},   // 20261019 ZJH 同一项两张图：取大的容量
                            TrendReg{QStringLiteral("S2"), QStringLiteral("量"), QStringLiteral("w"), 2}});
    CHECK(store.registeredCount() == 2);
    for (quint64 n = 1; n <= 7; ++n) {
        const bool bValid = n != 4;   // 20261019 ZJH 第 4 件无效
        store.record(QStringLiteral("S1"), n, {ev("测", "d", QVariant::fromValue(static_cast<float>(n) * 1.5f), bValid), ev("测", "other", 9)});
    }
    store.record(QStringLiteral("S1"), 8, {ev("测", "other", 9)});   // 20261019 ZJH 这一件里没有这一项：无效点
    store.record(QStringLiteral("S3"), 9, {ev("测", "d", 1)});   // 20261019 ZJH 没登记的工位：不记
    const QVector<TrendPoint> s1 = store.series(QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("d"));
    INFO(seriesText(s1));
    REQUIRE(s1.size() == 5);   // 20261019 ZJH 最新 5 件：4..8
    CHECK(s1.first().nPartNo == 4);
    CHECK_FALSE(s1.at(0).bValid);   // 20261019 ZJH 第 4 件：断线
    CHECK(s1.at(1).bValid);
    CHECK(s1.at(1).dValue == doctest::Approx(7.5));
    CHECK(s1.at(3).dValue == doctest::Approx(10.5));   // 20261019 ZJH 第 7 件
    CHECK_FALSE(s1.last().bValid);   // 20261019 ZJH 第 8 件没有这一项
    CHECK(store.series(QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("other")).isEmpty());   // 20261019 ZJH 没登记的项不记
    store.record(QStringLiteral("S2"), 1, {ev("量", "w", true), ev("量", "x", 1)});   // 20261019 ZJH 布尔也画（真 = 1）
    store.record(QStringLiteral("S2"), 2, {ev("量", "w", QStringLiteral("文字"))});   // 20261019 ZJH 文字不画：无效点
    const QVector<TrendPoint> s2 = store.series(QStringLiteral("S2"), QStringLiteral("量"), QStringLiteral("w"));
    REQUIRE(s2.size() == 2);
    CHECK(s2.at(0).bValid);
    CHECK(s2.at(0).dValue == doctest::Approx(1.0));
    CHECK_FALSE(s2.at(1).bValid);
    // 20261019 ZJH 换登记：S2 那项不要了（连数据丢）、S1 容量变 2（从最旧的截）
    store.setRegistrations({TrendReg{QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("d"), 2}});
    CHECK(store.registeredCount() == 1);
    CHECK(store.series(QStringLiteral("S2"), QStringLiteral("量"), QStringLiteral("w")).isEmpty());
    const QVector<TrendPoint> s1b = store.series(QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("d"));
    REQUIRE(s1b.size() == 2);
    CHECK(s1b.first().nPartNo == 7);   // 20261019 ZJH 留最新的两件
    store.record(QStringLiteral("S2"), 3, {ev("量", "w", 1)});   // 20261019 ZJH S2 不再登记：不记
    CHECK(store.series(QStringLiteral("S2"), QStringLiteral("量"), QStringLiteral("w")).isEmpty());
    store.clear();   // 20261019 ZJH 清数据、登记留着
    CHECK(store.series(QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("d")).isEmpty());
    CHECK(store.registeredCount() == 1);
    store.record(QStringLiteral("S1"), 10, {ev("测", "d", 2)});
    CHECK(store.series(QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("d")).size() == 1);
    store.setRegistrations({TrendReg{QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("d"), 99999}});   // 20261019 ZJH 容量钳到上限
    for (quint64 n = 0; n < 2100; ++n) store.record(QStringLiteral("S1"), n, {ev("测", "d", 1)});
    CHECK(store.series(QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("d")).size() == ExposeTrendStore::kMaxCapacity);
}

TEST_CASE("Q14e review trend store: the largest capacity wins in any order, integers count, items are told apart by node, capacity is at least 1, record says whether anything was kept") {
    ExposeTrendStore store;
    store.setRegistrations({TrendReg{QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("d"), 5},
                            TrendReg{QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("d"), 3},   // 20261019 ZJH 反过来登记：照样取 5（不是后者胜）
                            TrendReg{QStringLiteral("S2"), QStringLiteral("量"), QStringLiteral("w"), 0}});   // 20261019 ZJH 容量 0 钳成 1
    for (quint64 n = 1; n <= 6; ++n) CHECK(store.record(QStringLiteral("S1"), n, {ev("别", "d", 9), ev("测", "d", QVariant::fromValue<qint32>(static_cast<qint32>(n)))}));
    const QVector<TrendPoint> s = store.series(QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("d"));
    REQUIRE(s.size() == 5);
    CHECK(s.last().bValid);   // 20261019 ZJH 整数也画
    CHECK(s.last().dValue == doctest::Approx(6));   // 20261019 ZJH 按节点认：别的节点同名引用的 9 不算
    store.record(QStringLiteral("S2"), 1, {ev("量", "w", 1)});
    store.record(QStringLiteral("S2"), 2, {ev("量", "w", 2)});
    CHECK(store.series(QStringLiteral("S2"), QStringLiteral("量"), QStringLiteral("w")).size() == 1);
    CHECK_FALSE(store.record(QStringLiteral("S9"), 1, {ev("测", "d", 1)}));   // 20261019 ZJH 没登记的工位：没记（不叫重画）
}

TEST_CASE("Q14e review multi values: a list is usable when computed and the node did not fail, even if its first value could not be converted") {
    ExposedValue v = ev("测", "d", QVariant(), false);   // 20261019 ZJH 首值转不了：没有有效位
    v.nFlags = exposeflag::kComputed | exposeflag::kNotConvertible | exposeflag::kMulti;
    CHECK_FALSE(exposedValuesUsable(v));   // 20261019 ZJH 没有多值
    v.lstValues = {QVariant(), 2.0f};
    CHECK(exposedValuesUsable(v));   // 20261019 ZJH 有多值、算了：整串能显示
    v.nFlags |= exposeflag::kNodeFailed;
    CHECK_FALSE(exposedValuesUsable(v));   // 20261019 ZJH 节点没跑成
    v.nFlags = exposeflag::kMulti;
    CHECK_FALSE(exposedValuesUsable(v));   // 20261019 ZJH 本轮没算
}

TEST_CASE("Q14e table cells prop: out-of-range, unreadable, duplicate and empty cells are dropped; sorted; round-trips") {
    QVariantList lst;
    lst << QVariantMap{{QStringLiteral("r"), 0}, {QStringLiteral("c"), 1}, {QStringLiteral("text"), QStringLiteral("直径")}}
        << QVariantMap{{QStringLiteral("r"), 1}, {QStringLiteral("c"), 0}, {QStringLiteral("expose"), QStringLiteral(" 距离 ")}}
        << QVariantMap{{QStringLiteral("r"), 0}, {QStringLiteral("c"), 0}, {QStringLiteral("text"), QStringLiteral("旧")}}
        << QVariantMap{{QStringLiteral("r"), 0}, {QStringLiteral("c"), 0}, {QStringLiteral("text"), QStringLiteral("新")}}   // 20261019 ZJH 重复：留后一个
        << QVariantMap{{QStringLiteral("r"), 5}, {QStringLiteral("c"), 0}, {QStringLiteral("text"), QStringLiteral("出界")}}
        << QVariantMap{{QStringLiteral("r"), QStringLiteral("x")}, {QStringLiteral("c"), 0}, {QStringLiteral("text"), QStringLiteral("读不出")}}
        << QVariantMap{{QStringLiteral("r"), 1}, {QStringLiteral("c"), 2}}   // 20261019 ZJH 空格
        << QStringLiteral("不是对象");
    const QVector<UiTableCell> vec = uiTableCellsFromProp(lst, 2, 3);
    REQUIRE(vec.size() == 3);
    CHECK(vec.at(0) == UiTableCell{0, 0, QStringLiteral("新"), QString()});
    CHECK(vec.at(1) == UiTableCell{0, 1, QStringLiteral("直径"), QString()});
    CHECK(vec.at(2) == UiTableCell{1, 0, QString(), QStringLiteral("距离")});
    CHECK(uiTableCellsFromProp(uiTableCellsToProp(vec), 2, 3) == vec);
    CHECK_FALSE(uiTableCellsToProp(vec).at(0).toMap().contains(QStringLiteral("expose")));   // 20261019 ZJH 空字段不写
    CHECK_FALSE(uiTableCellsToProp(vec).at(2).toMap().contains(QStringLiteral("text")));   // 20261019 ZJH 只连了开放项的格：不写空文字
    QVariantList lstClear = lst;   // 20261019 ZJH 后来同位置写成空格：清掉前面的
    lstClear << QVariantMap{{QStringLiteral("r"), 0}, {QStringLiteral("c"), 1}};
    CHECK(uiTableCellsFromProp(lstClear, 2, 3).size() == 2);
    CHECK(uiTableCellsFromProp(lst, 1, 1).size() == 1);   // 20261019 ZJH 表缩小：出界的丢
}

TEST_CASE("Q14e table fill: fixed texts, values override, multi-values spill right or down until the edge or another bound cell, missing values show a dash") {
    const QVector<UiTableCell> vecCells{{0, 0, QStringLiteral("间距"), QString()}, {0, 1, QStringLiteral("盖掉"), QStringLiteral("距离")},
                                        {1, 0, QStringLiteral("角"), QString()}, {1, 1, QString(), QStringLiteral("角度")}, {1, 3, QString(), QStringLiteral("挡")}};
    QHash<QPair<int, int>, UiTableCellValue> hash;
    hash.insert(qMakePair(0, 1), UiTableCellValue{{QStringLiteral("1.00"), QStringLiteral("2.00"), QStringLiteral("3.00"), QStringLiteral("4.00")}, QStringLiteral("来源")});
    hash.insert(qMakePair(1, 1), UiTableCellValue{{QStringLiteral("10"), QStringLiteral("20"), QStringLiteral("30")}, QStringLiteral("角度来源")});
    // 20261019 ZJH 「挡」那一格没有值
    const QVector<UiTableShown> vec = uiTableFill(2, 4, false, vecCells, hash);
    REQUIRE(vec.size() == 8);
    CHECK(vec.at(0).strText == QStringLiteral("间距"));
    CHECK_FALSE(vec.at(0).bValue);
    CHECK(vec.at(1).strText == QStringLiteral("1.00"));   // 20261019 ZJH 值盖过文字
    CHECK(vec.at(1).bValue);
    CHECK(vec.at(2).strText == QStringLiteral("2.00"));
    CHECK(vec.at(3).strText == QStringLiteral("3.00"));
    CHECK(vec.at(1).strTip == QStringLiteral("1.00\n来源（还有 1 个没显示：格子不够）"));   // 20261019 ZJH 到边截掉一个；评审 B-D12：悬停先给完整的值
    CHECK(vec.at(2).strTip == QStringLiteral("2.00\n来源"));   // 20261019 ZJH 铺出去的格：自己的值 + 来源
    CHECK(vec.at(0).strTip == QStringLiteral("间距"));   // 20261019 ZJH 只写了固定文字的格：悬停 = 文字
    CHECK(vec.at(5).strText == QStringLiteral("10"));
    CHECK(vec.at(6).strText == QStringLiteral("20"));
    CHECK(vec.at(7).strText == QStringLiteral("—"));   // 20261019 ZJH 撞上「挡」：停；「挡」自己没有值
    CHECK(vec.at(5).strTip == QStringLiteral("10\n角度来源（还有 1 个没显示：格子不够）"));
    // 20261019 ZJH 垂直：往下铺
    const QVector<UiTableShown> vecV = uiTableFill(3, 2, true, {{0, 0, QString(), QStringLiteral("距离")}}, {{qMakePair(0, 0), UiTableCellValue{{QStringLiteral("a"), QStringLiteral("b")}, QString()}}});
    REQUIRE(vecV.size() == 6);
    CHECK(vecV.at(0).strText == QStringLiteral("a"));
    CHECK(vecV.at(2).strText == QStringLiteral("b"));
    CHECK(vecV.at(1).strText.isEmpty());
    CHECK(vecV.at(0).strTip == QStringLiteral("a"));   // 20261019 ZJH 没截、没有来源：悬停就是值
    CHECK(vecV.at(2).bValue);   // 20261019 ZJH 铺出去的格也算值
    // 20261019 ZJH 评审 B-G7：2 × 1 垂直、起始格 3 个值——到底截掉 1 个（越界会崩：变异 11）
    const QVector<UiTableShown> vecE = uiTableFill(2, 1, true, {{0, 0, QString(), QStringLiteral("距离")}}, {{qMakePair(0, 0), UiTableCellValue{{QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}, QStringLiteral("源")}}});
    REQUIRE(vecE.size() == 2);
    CHECK(vecE.at(1).strText == QStringLiteral("b"));
    CHECK(vecE.at(1).bValue);
    CHECK(vecE.at(1).strTip == QStringLiteral("b\n源"));
    CHECK(vecE.at(0).strTip == QStringLiteral("a\n源（还有 1 个没显示：格子不够）"));
    CHECK(uiTableFill(0, 3, false, {}, {}).isEmpty());
}

TEST_CASE("Q14e plot range and ticks: auto pads 5 percent, a constant gets plus or minus one, nothing gives 0..1, shown limits count, fixed swaps and widens") {
    const double dNaN = std::nan("");
    UiPlotRange r = uiPlotRange({{1, 3, dNaN}, {2}}, true, 0, 0, false, 0, 0);
    CHECK(r.dMin == doctest::Approx(0.9));
    CHECK(r.dMax == doctest::Approx(3.1));
    r = uiPlotRange({{5, 5}}, true, 0, 0, false, 0, 0);
    CHECK(r.dMin == doctest::Approx(4));
    CHECK(r.dMax == doctest::Approx(6));
    r = uiPlotRange({{100, 100}}, true, 0, 0, false, 0, 0);   // 20261019 ZJH Q14e 变异 M18：常数按 |值| × 5% 加宽（比 1 大时）
    CHECK(r.dMin == 95);
    CHECK(r.dMax == 105);
    r = uiPlotRange({{1e20}}, true, 0, 0, false, 0, 0);   // 20261019 ZJH 极大的常数：±1 会被浮点吞掉、量程为 0
    CHECK(r.dMax > r.dMin);
    CHECK(r.dMax - r.dMin == doctest::Approx(1e19));
    r = uiPlotRange({{}, {dNaN}}, true, 0, 0, false, 0, 0);
    CHECK(r.dMin == doctest::Approx(0));
    CHECK(r.dMax == doctest::Approx(1));
    r = uiPlotRange({{10, 20}}, true, 0, 0, true, 8, 21);   // 20261019 ZJH 边界也看得见
    CHECK(r.dMin == doctest::Approx(8 - 0.65));
    CHECK(r.dMax == doctest::Approx(21 + 0.65));
    r = uiPlotRange({{10, 20}}, false, 50, -50, false, 0, 0);   // 20261019 ZJH 固定：反了对调
    CHECK(r.dMin == doctest::Approx(-50));
    CHECK(r.dMax == doctest::Approx(50));
    r = uiPlotRange({{10}}, false, 3, 3, false, 0, 0);
    CHECK(r.dMax == doctest::Approx(4));
    const QVector<double> vecT = uiNiceTicks(0, 10, 6);
    CHECK(vecT == QVector<double>({0, 2, 4, 6, 8, 10}));
    const QVector<double> vecT2 = uiNiceTicks(0.9, 3.1, 5);
    CHECK(vecT2 == QVector<double>({1, 2, 3}));   // 20261019 ZJH 粗步长 0.55 → 取 1（0.5 不够）
    CHECK(uiNiceTicks(5, 5, 5) == QVector<double>({5, 5}));   // 20261019 ZJH 退化：两端
    const QVector<double> vecNeg = uiNiceTicks(-1, 1, 5);
    CHECK(vecNeg.contains(0.0));
    CHECK(uiNiceTicks(-0.3, 0.3, 7).contains(0.0));   // 20261019 ZJH 浮点误差留下的极小值写成 0
    CHECK(uiNiceTicks(0, 2, 10, 1.0) == QVector<double>({0, 1, 2}));   // 20261019 ZJH 评审 A：横轴最小步长 1，不画 0.5
    // 20261019 ZJH 评审 A：极大常数——±1 会被吞掉，按 5% 加宽；溢出的退回 0–1
    r = uiPlotRange({{1e17, 1e17}}, true, 0, 0, false, 0, 0);
    CHECK(r.dMax > r.dMin);
    r = uiPlotRange({{std::numeric_limits<double>::max(), std::numeric_limits<double>::max()}}, true, 0, 0, false, 0, 0);   // 20261019 ZJH 加宽就溢出
    CHECK(r.dMin == doctest::Approx(0));
    CHECK(r.dMax == doctest::Approx(1));
}

TEST_CASE("Q14e image import: copies by content into prefix/ui, the same image only once, refuses unknown extensions and unreadable files") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strRecipes = dir.filePath(QStringLiteral("recipes"));
    QImage img(8, 6, QImage::Format_RGB32);
    img.fill(Qt::red);
    const QString strSrc = dir.filePath(QStringLiteral("徽标.PNG"));
    REQUIRE(img.save(strSrc, "PNG"));
    QString strWhy;
    const QString strRel = uiImportImage(strSrc, QStringLiteral("assets/φ12"), strRecipes, &strWhy);
    INFO(strWhy.toStdString());
    REQUIRE(!strRel.isEmpty());
    CHECK(strRel.startsWith(QStringLiteral("assets/φ12/ui/")));
    CHECK(strRel.endsWith(QStringLiteral(".png")));   // 20261019 ZJH 扩展名小写
    CHECK(QFileInfo(strRel).completeBaseName().size() == 12);   // 20261019 ZJH 内容哈希前 12 位
    CHECK(QFile::exists(uiImagePath(strRel, strRecipes)));
    const QString strCopy = dir.filePath(QStringLiteral("另一个名字.png"));
    REQUIRE(QFile::copy(strSrc, strCopy));
    CHECK(uiImportImage(strCopy, QStringLiteral("assets/φ12"), strRecipes) == strRel);   // 20261019 ZJH 同一张图：同一个文件
    CHECK(QDir(QFileInfo(uiImagePath(strRel, strRecipes)).absolutePath()).entryList(QDir::Files).size() == 1);
    CHECK(uiImportImage(strSrc, QString(), strRecipes).startsWith(QStringLiteral("assets/ui/")));   // 20261019 ZJH 前缀空 = assets
    CHECK(uiImportImage(strSrc, QStringLiteral("assets/配方A/"), strRecipes).startsWith(QStringLiteral("assets/配方A/ui/")));   // 20261019 ZJH 评审 A：前缀带尾斜杠不出 //
    const QString strTxt = dir.filePath(QStringLiteral("a.gif"));
    QFile f(strTxt);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write("GIF89a");
    f.close();
    strWhy.clear();
    CHECK(uiImportImage(strTxt, QStringLiteral("assets"), strRecipes, &strWhy).isEmpty());
    CHECK(strWhy == QStringLiteral("只认 png / bmp / jpg 图片"));
    const QString strBad = dir.filePath(QStringLiteral("坏.png"));
    QFile fb(strBad);
    REQUIRE(fb.open(QIODevice::WriteOnly));
    fb.write("not a png");
    fb.close();
    strWhy.clear();
    CHECK(uiImportImage(strBad, QStringLiteral("assets"), strRecipes, &strWhy).isEmpty());
    CHECK(strWhy == QStringLiteral("「坏.png」不是能读的图片"));
    CHECK(uiImagePath(QString(), strRecipes).isEmpty());
    CHECK(uiImagePath(QStringLiteral("C:/x/y.png"), strRecipes) == QStringLiteral("C:/x/y.png"));
}
