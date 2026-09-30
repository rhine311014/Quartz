// 20260914 ZJH M1-T5（学基恩士 K5「判定页」）的纯逻辑层。
//
// 两条判据的代价都不是"不好看"：
// ① ±公差算错一位小数，写回参数的数与界面显示的对不上，用户会以为改没生效再改一次；算反了（min>max）
//    每一件都判 NG，现场会以为相机坏了。
// ② 上下限的参数键猜错，公差会写进一个不存在的参数——setParam 会拒，但用户看到的只是"改不了"。
//    尤其不能把 Field/Expert 里那些 xxxMin（搜索范围之类的算法参数）当成判定限去改。
#include <doctest/doctest.h>

#include "JudgeMath.h"
#include <QJsonArray>      // 20260929 ZJH P5e-4：改过那一条的新原文
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>

using namespace quartz;
using namespace quartz::ui;

namespace {
abi::ParamSpec spec(const char* szKey, abi::ParamTier tier) {
    abi::ParamSpec s;
    s.strKey = QString::fromUtf8(szKey);
    s.tier = tier;
    s.type = abi::ParamType::Double;
    return s;
}
}   // namespace

TEST_CASE("JudgeMath: 总体计划给的验收——找圆直径 80.3，±2% → 78.7 / 81.9") {
    // 20260914 ZJH 这是总体计划 M1-T5 原文的验收算例，一位小数
    const ToleranceRange r = toleranceRange(80.3, 2.0, true, 1);
    CHECK(r.dMin == doctest::Approx(78.7));
    CHECK(r.dMax == doctest::Approx(81.9));
}

TEST_CASE("JudgeMath: 绝对公差、负公差按绝对值、负当前值不翻转") {
    const ToleranceRange a = toleranceRange(100.0, 0.5, false, 2);
    CHECK(a.dMin == doctest::Approx(99.5));
    CHECK(a.dMax == doctest::Approx(100.5));
    // 20260914 ZJH ±(-2) 没有意义，写它的人想表达的就是 ±2；min 必须 ≤ max
    const ToleranceRange b = toleranceRange(100.0, -2.0, false, 2);
    CHECK(b.dMin == doctest::Approx(98.0));
    CHECK(b.dMax == doctest::Approx(102.0));
    // 20260914 ZJH 当前值是负数（位置偏移可以为负）时百分比幅度仍是正的，否则 min/max 会翻过来
    const ToleranceRange c = toleranceRange(-50.0, 10.0, true, 1);
    CHECK(c.dMin == doctest::Approx(-55.0));
    CHECK(c.dMax == doctest::Approx(-45.0));
    CHECK(c.dMin <= c.dMax);
}

TEST_CASE("JudgeMath: 按规格小数位四舍五入——写回的数要与参数表显示的一致") {
    const ToleranceRange r = toleranceRange(10.0, 1.0 / 3.0, false, 2);
    CHECK(r.dMin == doctest::Approx(9.67));
    CHECK(r.dMax == doctest::Approx(10.33));
    const ToleranceRange z = toleranceRange(10.4, 0.3, false, 0);   // 0 位：取整
    CHECK(z.dMin == doctest::Approx(10.0));
    CHECK(z.dMax == doctest::Approx(11.0));
}

TEST_CASE("JudgeMath: fieldOfSource 取最后一个点号之后") {
    CHECK(fieldOfSource(QStringLiteral("找圆.diameter")) == QStringLiteral("diameter"));
    // 20260914 ZJH 节点名本身可能带点（用户起的名字），要取**最后一个**点号
    CHECK(fieldOfSource(QStringLiteral("工位1.找圆.diameter")) == QStringLiteral("diameter"));
    CHECK(fieldOfSource(QStringLiteral("diameter")) == QStringLiteral("diameter"));   // 没点号原样返回
}

TEST_CASE("JudgeMath: 找圆的直径 → diameterMin/diameterMax，只认 Judge 档") {
    const QVector<abi::ParamSpec> specs = {
        spec("circleRoi", abi::ParamTier::Field),
        spec("scaleRowMin", abi::ParamTier::Expert),   // 算法参数，名字像限值但不是
        spec("diameterMin", abi::ParamTier::Judge),
        spec("diameterMax", abi::ParamTier::Judge),
        spec("roundnessMax", abi::ParamTier::Judge),
    };
    const LimitKeys k = limitKeysFor(specs, QStringLiteral("diameter"));
    REQUIRE(k.found());
    CHECK(k.strMinKey == QStringLiteral("diameterMin"));
    CHECK(k.strMaxKey == QStringLiteral("diameterMax"));
    // 20260914 ZJH 圆度只有上限：单边限，下限键为空——判定页据此只让用户填上限
    const LimitKeys r = limitKeysFor(specs, QStringLiteral("roundness"));
    REQUIRE(r.found());
    CHECK(r.strMinKey.isEmpty());
    CHECK(r.strMaxKey == QStringLiteral("roundnessMax"));
    // 20260914 ZJH Expert 档的 scaleRow 不能被当成判定限：把公差写进搜索范围会把算子搞坏
    CHECK_FALSE(limitKeysFor(specs, QStringLiteral("scaleRow")).found());
}

TEST_CASE("JudgeMath: 卡尺用裸 min/max——精确名没有时才回落") {
    const QVector<abi::ParamSpec> caliper = {
        spec("measureRoi", abi::ParamTier::Field),
        spec("min", abi::ParamTier::Judge),
        spec("max", abi::ParamTier::Judge),
    };
    const LimitKeys k = limitKeysFor(caliper, QStringLiteral("value"));
    REQUIRE(k.found());
    CHECK(k.strMinKey == QStringLiteral("min"));
    CHECK(k.strMaxKey == QStringLiteral("max"));
    // 20260914 ZJH 同时有 diameterMin 与 min 时，min 管的必定是别的项，不能拿来改直径
    const QVector<abi::ParamSpec> both = {
        spec("diameterMin", abi::ParamTier::Judge), spec("diameterMax", abi::ParamTier::Judge),
        spec("min", abi::ParamTier::Judge), spec("max", abi::ParamTier::Judge),
    };
    const LimitKeys d = limitKeysFor(both, QStringLiteral("diameter"));
    CHECK(d.strMinKey == QStringLiteral("diameterMin"));
    CHECK(d.strMaxKey == QStringLiteral("diameterMax"));
    // 裸 min/max 若标的是 Field 档（不是判定），不回落
    const QVector<abi::ParamSpec> fieldMinMax = { spec("min", abi::ParamTier::Field), spec("max", abi::ParamTier::Field) };
    CHECK_FALSE(limitKeysFor(fieldMinMax, QStringLiteral("value")).found());
    CHECK_FALSE(limitKeysFor(caliper, QString()).found());   // 空字段名
}

TEST_CASE("JudgeMath: limitEditError——写反、不是数、没有键各自一句话；合法返回空") {
    LimitKeys both;
    both.strMinKey = QStringLiteral("diameterMin");
    both.strMaxKey = QStringLiteral("diameterMax");
    CHECK(limitEditError(both, 385.0, 420.0).isEmpty());
    CHECK(limitEditError(both, 420.0, 420.0).isEmpty());   // 相等允许（点公差）
    CHECK(limitEditError(both, 421.0, 420.0).contains(QStringLiteral("大于上限")));
    CHECK(limitEditError(both, std::nan(""), 420.0).contains(QStringLiteral("下限不是一个数")));
    LimitKeys onlyMax;
    onlyMax.strMaxKey = QStringLiteral("roundnessMax");
    CHECK(limitEditError(onlyMax, 999.0, 1.0).isEmpty());   // 单边限：下限那一栏不参与
    CHECK_FALSE(limitEditError(LimitKeys{}, 0.0, 1.0).isEmpty());
}

// 20260925 ZJH A7（阿丘对照时挖出、已核代码坐实）：改限小窗把原来不限的一边预填成当前实测，
// 写回只比「≠ 原值」——只想改上限的人点「写入」，下限就被写成了当前实测值，约一半的件在这一项判 NG
TEST_CASE("A7 改限: 原本不限的一边，没动过就保持不限") {
    const double kOpen = -1e9;
    // 事故那一格：原本不限、框里预填了 12.3、用户没碰 → 必须还是哨兵
    CHECK(effectiveLimit(true, false, 12.3, kOpen) == kOpen);
    // 用户真的改了那一边：写他改的值
    CHECK(effectiveLimit(true, true, 11.0, kOpen) == 11.0);
    // 原本就有限值：框里是多少就是多少（没动过时它本来就等于原值）
    CHECK(effectiveLimit(false, false, 10.0, 10.0) == 10.0);
    CHECK(effectiveLimit(false, true, 9.5, 10.0) == 9.5);
}

TEST_CASE("A7 改限: 试算 NG 件数与运行时判定同口径（单边限、哨兵）") {
    const QVector<double> v = {9.0, 10.0, 11.0, 12.0, 13.0};
    CHECK(limitImpact(v, -1e9, 1e9).nNg == 0);          // 两边都不限
    CHECK(limitImpact(v, 10.0, 12.0).nNg == 2);         // 9 与 13 出界，边界值算合格
    CHECK(limitImpact(v, -1e9, 11.0).nNg == 2);         // 单边上限
    const LimitImpact r = limitImpact(v, 10.0, 1e9);
    CHECK(r.n == 5);
    CHECK(r.nNg == 1);
    CHECK(r.dMean == doctest::Approx(11.0));
    CHECK(limitImpact({}, 0.0, 1.0).n == 0);
}

TEST_CASE("A7 改限: 依据行——把「预填一边被连带写入」那种误操作标红") {
    // 40 件均匀散在 10~14 之间，下限原本不限、上限 20
    QVector<double> v;
    for (int i = 0; i < 40; ++i) v << 10.0 + 4.0 * i / 39.0;
    // 误操作：下限被写成当前实测 12.3 → 一下子多出将近一半 NG
    const LimitImpactLine bad = limitImpactLine(v, 0, QStringLiteral("09:12"), -1e9, 20.0, 12.3, 18.0);
    CHECK(bad.nLevel == 2);
    CHECK(bad.strText.contains(QStringLiteral("自 09:12 起")));
    CHECK(bad.strText.contains(QStringLiteral("多")));
    // 正常收紧上限：一件都不多 → 不标红
    const LimitImpactLine ok = limitImpactLine(v, 0, QString(), -1e9, 20.0, -1e9, 18.0);
    CHECK(ok.nLevel == 0);
    CHECK(ok.strText.contains(QStringLiteral("不变")));
    // 没量到的件数要说出来
    // 20260925 ZJH P1 复查 R6：并且说清是**从开始记录算起**的累计，不是「最近 n 件」那一段里的
    CHECK(limitImpactLine(v, 3, QString(), -1e9, 20.0, -1e9, 18.0).strText.contains(QStringLiteral("从开始记录算起另有 3 件没量到")));
    // 样本太少：标黄并写明
    const LimitImpactLine few = limitImpactLine(QVector<double>{11.0, 12.0}, 0, QString(), -1e9, 20.0, -1e9, 18.0);
    CHECK(few.nLevel == 1);
    CHECK(few.strText.contains(QStringLiteral("仅供参考")));
    // 一件数据都没有：明说没有，不给一个"0 件 NG"
    const LimitImpactLine none = limitImpactLine({}, 0, QString(), -1e9, 20.0, -1e9, 18.0);
    CHECK(none.nLevel == 1);
    CHECK(none.strText.contains(QStringLiteral("还没有")));
    // 20260928 ZJH ⑤b P3d：逐个检测的样本是「次」不是「件」（一件 N 个）
    const LimitImpactLine each = limitImpactLine(v, 3, QString(), -1e9, 20.0, 12.3, 18.0, QStringLiteral("次"));
    CHECK(each.strText.contains(QStringLiteral("最近 40 次")));
    CHECK(each.strText.contains(QStringLiteral("现限值 NG 0 次 → 新限值 NG")));
    CHECK(each.strText.contains(QStringLiteral("（多 ")));
    CHECK(each.strText.contains(QStringLiteral(" 次）")));
    CHECK(each.strText.contains(QStringLiteral("另有 3 次没量到")));
    CHECK_FALSE(each.strText.contains(QStringLiteral("件")));
}

namespace {
// 20260928 ZJH ⑤b P3d：判定页的检查项（逐个的带序号；节点「卡尺」、来源「卡尺.value」、限 11 ~ 13 mm）
abi::CheckItem judgeItem(const char* szName, double dValue, bool bOk, int nInst) {
    abi::CheckItem ci;
    ci.strNode = QStringLiteral("卡尺");
    ci.strName = QString::fromUtf8(szName);
    ci.strSource = QStringLiteral("卡尺.value");
    ci.dValue = dValue;
    ci.dMin = 11.0;
    ci.dMax = 13.0;
    ci.strUnit = QStringLiteral("mm");
    ci.bOk = bOk;
    ci.nInstance = nInst;
    return ci;
}
}   // namespace

TEST_CASE("⑤b P3d 判定页一行：逐个的同一项合成一行「宽度（3 个）」「3 个：10.5 ~ 13.5 mm」、任一个不合格判 NG、「±」按本件中位数；不是逐个的照旧") {
    const QVector<abi::CheckItem> vec{judgeItem("宽度", 12.0, true, 0), judgeItem("宽度", 13.5, false, 1), judgeItem("宽度", 10.5, false, 2)};
    const QVector<CheckItemGroup> groups = groupCheckItems(vec, QString());
    REQUIRE(groups.size() == 1);
    const JudgeRowView v = judgeRowView(vec, groups[0]);
    CHECK(v.strName == QStringLiteral("宽度（3 个）"));
    CHECK(v.strValue == QStringLiteral("3 个：10.5 ~ 13.5 mm"));
    CHECK_FALSE(v.bOk);
    CHECK_FALSE(v.bMissing);
    CHECK(v.dTolBase == 12.0);
    CHECK(v.strTolNote == QStringLiteral("本件 3 个的中位数"));
    const QVector<abi::CheckItem> vecOk{judgeItem("宽度", 12.0, true, 0), judgeItem("宽度", 12.4, true, 1)};
    CHECK(judgeRowView(vecOk, groupCheckItems(vecOk, QString())[0]).bOk);
    const QVector<abi::CheckItem> vecSame{judgeItem("宽度", 12.0, true, 0), judgeItem("宽度", 12.0, true, 1)};
    CHECK(judgeRowView(vecSame, groupCheckItems(vecSame, QString())[0]).strValue == QStringLiteral("2 个：12 mm"));   // 都一样：只写一个数
    const double kNaN = std::nan("");
    const QVector<abi::CheckItem> vecMiss{judgeItem("宽度", kNaN, false, 0), judgeItem("宽度", kNaN, false, 1)};
    const JudgeRowView vMiss = judgeRowView(vecMiss, groupCheckItems(vecMiss, QString())[0]);
    CHECK(vMiss.strValue == QStringLiteral("2 个：都没量到"));
    CHECK(vMiss.bMissing);
    CHECK(std::isnan(vMiss.dTolBase));
    // 不是逐个的：与原来一样
    const QVector<abi::CheckItem> vecPlain{judgeItem("外径", 12.5, true, -1), judgeItem("孔径", kNaN, false, -1)};
    const QVector<CheckItemGroup> gPlain = groupCheckItems(vecPlain, QString());
    REQUIRE(gPlain.size() == 2);
    const JudgeRowView vPlain = judgeRowView(vecPlain, gPlain[0]);
    CHECK(vPlain.strName == QStringLiteral("外径"));
    CHECK(vPlain.strValue == QStringLiteral("12.5 mm"));
    CHECK(vPlain.bOk);
    CHECK(vPlain.dTolBase == 12.5);
    CHECK(vPlain.strTolNote.isEmpty());
    const JudgeRowView vPlainMiss = judgeRowView(vecPlain, gPlain[1]);
    CHECK(vPlainMiss.strValue == QStringLiteral("—"));
    CHECK(vPlainMiss.bMissing);
    CHECK(std::isnan(vPlainMiss.dTolBase));
}

// 20260928 ZJH ⑤b P7c（R12 / R13 + Ruling ⑤b-aa）：给了记录号就数件——样本来自几件、NG 的涉及几件；依据行补「（N 件）」「涉及 M 件」「K 个穴位合计」
TEST_CASE("⑤b P7c 改限: 按记录号数件——最近 N 次（M 件）、多 K 次涉及几件、几个穴位合计；不给记录号与原来一样") {
    // 20260928 ZJH 三件、每件两个穴：值 = {件1: 10, 13}{件2: 11, 12}{件3: 14, 10}
    const QVector<double> v = {10.0, 13.0, 11.0, 12.0, 14.0, 10.0};
    const QVector<quint64> rec = {1, 1, 2, 2, 3, 3};
    const LimitImpact r = limitImpact(v, -1e9, 12.5, rec);
    CHECK(r.n == 6);
    CHECK(r.nNg == 2);          // 13 与 14
    CHECK(r.nRecords == 3);
    CHECK(r.nNgRecords == 2);   // 件 1 与件 3
    const LimitImpact r2 = limitImpact(v, -1e9, 10.5, rec);                 // 件 2 的两个样本（11、12）都 NG：按件只算一件
    CHECK(r2.nNg == 4);
    CHECK(r2.nNgRecords == 3);
    CHECK(limitImpact(v, -1e9, 12.5).nRecords == 0);                        // 不给记录号不数
    CHECK(limitImpact(v, -1e9, 12.5, QVector<quint64>{1, 2}).nRecords == 0);   // 长度对不上不数
    CHECK(limitImpact({10.0, 13.0}, -1e9, 12.5, QVector<quint64>{1, 1, 2}).nRecords == 0);   // 比值长也不数（调用方没对齐）
    // 依据行：上限 20 → 11.5，新增 NG 的是 12、13、14（件 1、2、3）
    const LimitImpactLine line = limitImpactLine(v, 0, QStringLiteral("09:12"), -1e9, 20.0, -1e9, 11.5, QStringLiteral("次"), rec, 2);
    CHECK(line.strText.contains(QStringLiteral("最近 6 次（3 件，2 个穴位合计，自 09:12 起）")));
    CHECK(line.strText.contains(QStringLiteral("（多 3 次，涉及 3 件）")));
    // 只收紧到 13.5：新增 NG 只有 14（件 3）
    const LimitImpactLine one = limitImpactLine(v, 0, QString(), -1e9, 20.0, -1e9, 13.5, QStringLiteral("次"), rec, 0);
    CHECK(one.strText.contains(QStringLiteral("最近 6 次（3 件）")));
    CHECK(one.strText.contains(QStringLiteral("（多 1 次，涉及 1 件）")));
    // 收紧到 10.5：变的 4 个样本里件 2 占两个——涉及 3 件
    CHECK(limitImpactLine(v, 0, QString(), -1e9, 20.0, -1e9, 10.5, QStringLiteral("次"), rec, 0).strText.contains(QStringLiteral("（多 4 次，涉及 3 件）")));
    // 放宽：少的也数件
    const LimitImpactLine loose = limitImpactLine(v, 0, QString(), -1e9, 12.5, -1e9, 20.0, QStringLiteral("次"), rec, 0);
    CHECK(loose.strText.contains(QStringLiteral("（少 2 次，涉及 2 件）")));
    // 不变：不写涉及
    const LimitImpactLine same = limitImpactLine(v, 0, QString(), -1e9, 20.0, -1e9, 19.0, QStringLiteral("次"), rec, 0);
    CHECK(same.strText.contains(QStringLiteral("（不变）")));
    // 不给记录号、不分穴：与原来逐字相同
    const LimitImpactLine plain = limitImpactLine(v, 0, QStringLiteral("09:12"), -1e9, 20.0, -1e9, 13.5);
    CHECK(plain.strText.startsWith(QStringLiteral("最近 6 件（自 09:12 起）：")));
    CHECK(plain.strText.contains(QStringLiteral("（多 1 件）")));
}

// 20260929 ZJH P5d-3（表达式判定 裁定 P5-o，先红后绿）：判定页一行的「提示」——合格且标了提示：结论合格、判定写「提示」（算不出的 NaN 也是，不写 NG）；
// NG 压过提示；逐个的全组合格且有提示
TEST_CASE("P5d 判定页一行：提示项结论合格且标提示（算不出的也是）；NG 压过提示；逐个的全组合格且有提示") {
    abi::CheckItem warn = judgeItem("偏移", 0.8, true, -1);
    warn.bWarn = true;
    abi::CheckItem nan = judgeItem("算不出", std::nan(""), true, -1);
    nan.bWarn = true;
    abi::CheckItem both = judgeItem("两者", 0.8, false, -1);
    both.bWarn = true;
    const QVector<abi::CheckItem> vec{warn, nan, both, judgeItem("间距", 12.0, true, -1)};
    const QVector<CheckItemGroup> g = groupCheckItems(vec, QString());
    REQUIRE(g.size() == 4);
    const JudgeRowView v0 = judgeRowView(vec, g[0]);
    CHECK(v0.bOk);
    CHECK(v0.bWarn);
    const JudgeRowView v1 = judgeRowView(vec, g[1]);
    CHECK(v1.bOk);                // 算不出的提示：结论合格
    CHECK(v1.bWarn);
    CHECK(v1.bMissing);           // 值照旧写破折号、没有「±」基准
    CHECK(v1.strValue == QStringLiteral("—"));
    const JudgeRowView v2 = judgeRowView(vec, g[2]);
    CHECK_FALSE(v2.bOk);
    CHECK_FALSE(v2.bWarn);        // NG 压过提示
    CHECK_FALSE(judgeRowView(vec, g[3]).bWarn);
    abi::CheckItem iw = judgeItem("宽度", 13.4, true, 1);
    iw.bWarn = true;
    const QVector<abi::CheckItem> vecInst{judgeItem("宽度", 12.0, true, 0), iw};
    const JudgeRowView vi = judgeRowView(vecInst, groupCheckItems(vecInst, QString())[0]);
    CHECK(vi.bOk);
    CHECK(vi.bWarn);
    const QVector<abi::CheckItem> vecInstNg{judgeItem("宽度", 13.6, false, 0), iw};
    const JudgeRowView vn = judgeRowView(vecInstNg, groupCheckItems(vecInstNg, QString())[0]);
    CHECK_FALSE(vn.bOk);
    CHECK_FALSE(vn.bWarn);
}

// 20260929 ZJH P5e-4（表达式判定，先红后绿）：计算节点的检查项改限——上下限在 rules 原文那一条（按检查项名），两边都能改；
// 写回只写一次 rules（改过那一条的新原文）。别的算子照旧按判定档的键、改哪边写哪边
TEST_CASE("P5e 改限: 计算节点的项上下限在规则原文里——键指到那一条、两边都能改、照样拦写反；别的算子照旧按判定档的键") {
    const LimitKeys k = limitKeysOf(QStringLiteral("Calc"), {}, QStringLiteral("计算.value1"), QStringLiteral("间距"));
    CHECK(k.isRule());
    CHECK(k.found());
    CHECK(k.strRuleItem == QStringLiteral("间距"));
    CHECK(k.strMinKey == QStringLiteral("rules"));
    CHECK(k.strMaxKey == QStringLiteral("rules"));
    CHECK(limitEditError(k, 5, 1).contains(QStringLiteral("大于上限")));
    const QVector<abi::ParamSpec> vecCircle{spec("diameterMin", abi::ParamTier::Judge), spec("diameterMax", abi::ParamTier::Judge)};
    const LimitKeys kc = limitKeysOf(QStringLiteral("FindCircle"), vecCircle, QStringLiteral("找圆.diameter"), QStringLiteral("直径"));
    CHECK_FALSE(kc.isRule());
    CHECK(kc.strMinKey == QStringLiteral("diameterMin"));
    CHECK(kc.strMaxKey == QStringLiteral("diameterMax"));
}

TEST_CASE("P5e 改限: 落成要写的参数——普通的改哪边写哪边（先下后上）；计算节点只写一次 rules；两边都没改不写；原文坏了 / 没这一条返回假") {
    QVector<QPair<QString, QVariant>> w;
    QString strErr;
    LimitKeys k;
    k.strMinKey = QStringLiteral("diameterMin");
    k.strMaxKey = QStringLiteral("diameterMax");
    REQUIRE(limitWrites(k, QString(), 78.7, 81.9, true, true, &w, &strErr));
    REQUIRE(w.size() == 2);
    CHECK(w[0].first == QStringLiteral("diameterMin"));
    CHECK(w[0].second.toDouble() == 78.7);
    CHECK(w[1].first == QStringLiteral("diameterMax"));
    CHECK(w[1].second.toDouble() == 81.9);
    REQUIRE(limitWrites(k, QString(), 78.7, 81.9, false, true, &w, &strErr));
    REQUIRE(w.size() == 1);
    CHECK(w[0].first == QStringLiteral("diameterMax"));
    REQUIRE(limitWrites(k, QString(), 78.7, 81.9, false, false, &w, &strErr));
    CHECK(w.isEmpty());
    LimitKeys kOne;                                    // 单边：只有上限的键
    kOne.strMaxKey = QStringLiteral("max");
    REQUIRE(limitWrites(kOne, QString(), 1, 2, true, true, &w, &strErr));
    REQUIRE(w.size() == 1);
    CHECK(w[0].first == QStringLiteral("max"));
    // 计算节点：只写一次 rules，别的条不动
    const LimitKeys kr = limitKeysOf(QStringLiteral("Calc"), {}, QStringLiteral("计算.value1"), QStringLiteral("间距"));
    const QString strRules = QString::fromUtf8(R"js([{"name": "间距", "expr": "1", "min": 0, "max": 5}, {"name": "偏移", "expr": "2", "max": 1}])js");
    REQUIRE(limitWrites(kr, strRules, 0.5, 4.5, true, false, &w, &strErr));
    REQUIRE(w.size() == 1);
    CHECK(w[0].first == QStringLiteral("rules"));
    const QJsonArray arr = QJsonDocument::fromJson(w[0].second.toString().toUtf8()).array();
    REQUIRE(arr.size() == 2);
    CHECK(arr[0].toObject().value(QStringLiteral("min")).toDouble() == 0.5);
    CHECK(arr[0].toObject().value(QStringLiteral("max")).toDouble() == 4.5);
    CHECK(arr[1].toObject().value(QStringLiteral("max")).toDouble() == 1.0);
    REQUIRE(limitWrites(kr, strRules, 0.5, 4.5, false, false, &w, &strErr));   // 两边都没改：不写
    CHECK(w.isEmpty());
    const LimitKeys kMissing = limitKeysOf(QStringLiteral("Calc"), {}, QStringLiteral("计算.value3"), QStringLiteral("没有"));
    CHECK_FALSE(limitWrites(kMissing, strRules, 0, 1, true, true, &w, &strErr));
    CHECK(strErr.contains(QStringLiteral("没有")));
    CHECK_FALSE(limitWrites(kr, QStringLiteral("[{"), 0, 1, true, true, &w, &strErr));
}
