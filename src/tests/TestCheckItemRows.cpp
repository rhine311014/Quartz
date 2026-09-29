#include "CheckItemRows.h"
#include <doctest/doctest.h>
#include <cmath>

using namespace quartz;
using namespace quartz::ui;

static abi::CheckItem item(const char* szNode, const char* szName, double dValue, double dMin, double dMax, bool bOk, const char* szUnit = "") {
    abi::CheckItem ci;
    ci.strNode = QString::fromUtf8(szNode); ci.strName = QString::fromUtf8(szName);
    ci.dValue = dValue; ci.dMin = dMin; ci.dMax = dMax; ci.bOk = bOk; ci.strUnit = QString::fromUtf8(szUnit);
    return ci;
}

TEST_CASE("五列文本与序号") {
    const auto rows = checkItemRows({item("找圆", "外径", 402.1, 385, 420, true, "mm"), item("卡尺", "边距", 7.9, 8.0, 9.0, false)}, QString());
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strIndex == QStringLiteral("1"));
    CHECK(rows[0].strName == QStringLiteral("外径"));
    CHECK(rows[0].strValue == QStringLiteral("402.1 mm"));
    CHECK(rows[0].strRange == QStringLiteral("385 ~ 420 mm"));
    CHECK(rows[0].strVerdict == QStringLiteral("OK"));
    CHECK(rows[0].state == CheckRowState::Ok);
    CHECK(rows[1].strVerdict == QStringLiteral("NG"));
    CHECK(rows[1].state == CheckRowState::Ng);
}

TEST_CASE("NaN 是缺值：值显示破折号、状态 Missing、判定 NG") {
    const auto rows = checkItemRows({item("找圆", "孔径", std::nan(""), 10, 12, false)}, QString());
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strValue == QStringLiteral("—"));
    CHECK(rows[0].state == CheckRowState::Missing);
    CHECK(rows[0].strVerdict == QStringLiteral("NG"));
}

TEST_CASE("NaN 值即使算子误报 bOk=true 仍强制判 NG（GeoCalcTool/OcrTool 依赖的交叉验证不变量）") {
    // 20260907 ZJH T5 终审 m5（D9a）：上面那条"NaN 是缺值"用例传的是 bOk=false，即使没有 "!bMissing" 这一半
    // （只看 !bOk）也会走到 NG，钉不住 checkItemRows() 真正的安全网。GeoCalcTool.cpp:199-209（intersect 求交点
    // 用 dValue=1.0 而不是恒 NaN，注释原话就是为了不撞上这条规则）与 OcrTool.cpp:211-215（charCount==0 时干脆
    // 不发置信度这一项，而不是发一条 dValue=NaN、bOk=true 的）两处都明确点名依赖
    // "strVerdict=(bOk && !bMissing)?OK:NG" 这条交叉验证：算子哪怕自己误判成 bOk=true，只要 dValue 是 NaN，
    // 面板也必须画红——这条防线专防"上游漏判"，必须由 bOk=true 的这组输入才能真正验证到
    const auto rows = checkItemRows({item("找圆", "半径", std::nan(""), 10, 12, true)}, QString());
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strValue == QStringLiteral("—"));
    CHECK(rows[0].state == CheckRowState::Missing);
    CHECK(rows[0].strVerdict == QStringLiteral("NG"));   // 核心断言：bOk=true 也压不过 NaN
}

TEST_CASE("无限范围的显示") {
    CHECK(formatRange(-1e9, 1e9, QString()) == QStringLiteral("—"));
    CHECK(formatRange(8.0, 1e9, QString()) == QStringLiteral("≥ 8"));
    CHECK(formatRange(-1e9, 0.2, QStringLiteral("mm")) == QStringLiteral("≤ 0.2 mm"));
}

TEST_CASE("两边不限时范围列破折号不接单位") {
    // 20260907 ZJH T5 终审 m5（D9b）：上面"无限范围的显示"用例第一条 formatRange(-1e9,1e9,QString()) 传的单位
    // 本来就是空串，测不出"两边都不限时单位被正确丢弃"——传空串和"丢弃了非空单位"在断言结果上没有区别。
    // 只有传一个非空单位、断言它没有出现在结果里，才能把"有意丢弃"与"单位恰好是空串所以什么都没差"区分开：
    // CheckItemRows.cpp 的 formatRange 两边都不限那一支提前 return "—"，根本不会走到追加单位的 if 分支
    CHECK(formatRange(-1e9, 1e9, QStringLiteral("mm")) == QStringLiteral("—"));
}

TEST_CASE("按节点过滤") {
    const auto rows = checkItemRows({item("找圆", "外径", 1, 0, 2, true), item("卡尺", "边距", 1, 0, 2, true)}, QStringLiteral("卡尺"));
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strName == QStringLiteral("边距"));
    CHECK(rows[0].strIndex == QStringLiteral("1"));   // 过滤后序号重排
}

// 20260914 ZJH M0-T2（缺口存档 U-07）：节点失败原因也要摆进检查项表。
// 这是操作员最可能看到它的地方——出问题时眼睛本来就盯着这张表，不必先学会"去画布上把鼠标停在节点卡上"。
TEST_CASE("失败节点行：接在检查项之后、序号续排、状态为 Ng") {
    const QVector<NodeError> vecErrors{
        {QStringLiteral("找圆"), QStringLiteral("HALCON 异常：#3510 圆心落在图像外")},
        {QStringLiteral("卡尺"), QStringLiteral("量测框推出图外")},
    };
    // 20260914 ZJH 第三个参数是起始序号：调用方先摆检查项、再把行数 +1 传进来，两段序号连续不重号
    const auto rows = nodeErrorRows(vecErrors, QString(), 3);
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strIndex == QStringLiteral("3"));
    CHECK(rows[1].strIndex == QStringLiteral("4"));
    // 20260914 ZJH 节点名与原因合并进第 1 列（表里唯一 Stretch、放不下自动省略号的那一列）。
    // 原因长度不可控，摆进 ResizeToContents 的「实测」列会把列宽撑到上千像素，而表格的横向滚动条是
    // **永久关闭**的——右边的「合格范围」「判定」会被整个挤出可视区，操作员看到一行红底却看不见判定
    CHECK(rows[0].strName == QStringLiteral("找圆：HALCON 异常：#3510 圆心落在图像外"));
    // 20260914 ZJH 实测与合格范围都无值可填，用与缺值行同样的破折号；判定列写「失败」而不是「NG」——
    // NG 是"量出来了但超差"，失败是"根本没量出来"，现场处理方式完全不同，不能混成一个词
    CHECK(rows[0].strValue == QStringLiteral("—"));
    CHECK(rows[0].strRange == QStringLiteral("—"));
    CHECK(rows[0].strVerdict == QStringLiteral("失败"));
    CHECK(rows[0].state == CheckRowState::Ng);
}

TEST_CASE("失败节点行：按节点过滤、空原因不出行") {
    const QVector<NodeError> vecErrors{
        {QStringLiteral("找圆"), QStringLiteral("圆心落在图像外")},
        {QStringLiteral("卡尺"), QStringLiteral("量测框推出图外")},
    };
    const auto rows = nodeErrorRows(vecErrors, QStringLiteral("卡尺"), 1);
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strName == QStringLiteral("卡尺：量测框推出图外"));
    CHECK(rows[0].strIndex == QStringLiteral("1"));
    // 20260914 ZJH 原因为空的节点**不出行**：正常跑完的节点占一行会把表撑满，而它没有任何信息量
    const QVector<NodeError> vecWithEmpty{{QStringLiteral("找圆"), QString()}};
    CHECK(nodeErrorRows(vecWithEmpty, QString(), 1).isEmpty());
}

TEST_CASE("M8-T2：行记得自己对应输入里的第几项，过滤后仍指向原表下标；失败行是 -1") {
    const auto rows = checkItemRows({item("找圆", "外径", 402.1, 385, 420, true), item("卡尺", "边距", 7.9, 8.0, 9.0, false),
                                     item("找圆", "圆度", 0.98, 0.95, 1e9, true)}, QStringLiteral("找圆"));
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].nItemIndex == 0);
    CHECK(rows[1].nItemIndex == 2);   // 中间那条被过滤掉了，下标不是 1
    CHECK(rows[1].strIndex == QStringLiteral("2"));   // 显示序号照旧连续
    const auto errs = nodeErrorRows({NodeError{QStringLiteral("卡尺"), QStringLiteral("量不到边")}}, QString(), 3);
    REQUIRE(errs.size() == 1);
    CHECK(errs[0].nItemIndex == -1);
}

// 20260928 ZJH ⑤b P3b：逐个检测的项（引擎写回时盖了序号），来源缺省「卡尺.value」、单位 mm
static abi::CheckItem inst(const char* szName, double dValue, double dMin, double dMax, bool bOk, int nInst, const char* szSource = "卡尺.value") {
    abi::CheckItem ci = item("卡尺", szName, dValue, dMin, dMax, bOk, "mm");
    ci.strSource = QString::fromUtf8(szSource);
    ci.nInstance = nInst;
    return ci;
}

TEST_CASE("⑤b P3b 检查项表：逐个的同一项全部合格折成一行「宽度（3 个全部合格）11.9 ~ 12.4」，双击指向第一个") {
    const auto rows = checkItemRows({inst("宽度", 12.4, 11, 13, true, 0), inst("宽度", 11.9, 11, 13, true, 1), inst("宽度", 12.1, 11, 13, true, 2)}, QString());
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strIndex == QStringLiteral("1"));
    CHECK(rows[0].strName == QStringLiteral("宽度（3 个全部合格）"));
    CHECK(rows[0].strValue == QStringLiteral("11.9 ~ 12.4 mm"));
    CHECK(rows[0].strRange == QStringLiteral("11 ~ 13 mm"));
    CHECK(rows[0].strVerdict == QStringLiteral("OK"));
    CHECK(rows[0].state == CheckRowState::Ok);
    CHECK(rows[0].nItemIndex == 0);
}

TEST_CASE("⑤b P3b 检查项表：不合格 / 缺值的逐个展开「#2 宽度」，其余折成「宽度（其余 2 个合格）」；补项的原因挂提示；不是逐个的照旧") {
    abi::CheckItem miss = inst("宽度", std::nan(""), 11, 13, false, 2);
    miss.strNote = QStringLiteral("量不到边对");
    const auto rows = checkItemRows({item("找圆", "外径", 402.1, 385, 420, true, "mm"), inst("宽度", 12.0, 11, 13, true, 0),
                                     inst("宽度", 13.5, 11, 13, false, 1), miss, inst("宽度", 12.2, 11, 13, true, 3)}, QString());
    REQUIRE(rows.size() == 4);
    CHECK(rows[0].strName == QStringLiteral("外径"));
    CHECK(rows[1].strName == QStringLiteral("#2 宽度"));
    CHECK(rows[1].strValue == QStringLiteral("13.5 mm"));
    CHECK(rows[1].strVerdict == QStringLiteral("NG"));
    CHECK(rows[1].state == CheckRowState::Ng);
    CHECK(rows[1].nItemIndex == 2);
    CHECK(rows[2].strName == QStringLiteral("#3 宽度"));
    CHECK(rows[2].strValue == QStringLiteral("—"));
    CHECK(rows[2].state == CheckRowState::Missing);
    CHECK(rows[2].strTip == QStringLiteral("量不到边对"));
    CHECK(rows[2].nItemIndex == 3);
    CHECK(rows[3].strName == QStringLiteral("宽度（其余 2 个合格）"));
    CHECK(rows[3].strValue == QStringLiteral("12 ~ 12.2 mm"));
    CHECK(rows[3].state == CheckRowState::Ok);
    CHECK(rows[3].nItemIndex == 1);
    CHECK(rows[3].strIndex == QStringLiteral("4"));   // 序号照旧连续
}

TEST_CASE("⑤b P3b 检查项表：穴位模式写「2 号穴」；同名不同来源不并；只合格一个时值不写成区间") {
    abi::CheckItem cav = inst("宽度", 13.5, 11, 13, false, 1);
    cav.bCavity = true;
    const auto rows = checkItemRows({inst("宽度", 12.0, 11, 13, true, 0), cav, inst("码文", 1, 1, 1e9, true, 0, "读码.text"), inst("码文", 1, 1, 1e9, true, 0, "读码.grade")}, QString());
    REQUIRE(rows.size() == 4);
    CHECK(rows[0].strName == QStringLiteral("2 号穴 宽度"));
    CHECK(rows[1].strName == QStringLiteral("宽度（其余 1 个合格）"));
    CHECK(rows[1].strValue == QStringLiteral("12 mm"));
    CHECK(rows[2].strName == QStringLiteral("码文（1 个全部合格）"));
    CHECK(rows[3].strName == QStringLiteral("码文（1 个全部合格）"));
}

TEST_CASE("⑤b P3b 分组：按（节点, 来源, 名称）成组；最差 = 缺值优先、其次超出最多；合格项的最小最大；不是逐个的各自一组") {
    const QVector<abi::CheckItem> vec{inst("宽度", 12.0, 11, 13, true, 0), inst("宽度", 13.2, 11, 13, false, 1), inst("宽度", 10.1, 11, 13, false, 2),
                                      inst("宽度", 12.6, 11, 13, true, 3), item("找圆", "外径", 402.1, 385, 420, true), item("找圆", "外径", 402.2, 385, 420, true)};
    const QVector<CheckItemGroup> groups = groupCheckItems(vec, QString());
    REQUIRE(groups.size() == 3);
    CHECK(groups[0].bPerInstance);
    CHECK(groups[0].vecIndex == QVector<int>{0, 1, 2, 3});
    CHECK(groups[0].nOk == 2);
    CHECK(groups[0].nWorst == 2);   // 10.1 低于下限 0.9，比 13.2 超上限 0.2 多
    CHECK(groups[0].dLo == 12.0);
    CHECK(groups[0].dHi == 12.6);
    CHECK_FALSE(groups[1].bPerInstance);
    CHECK(groups[1].vecIndex == QVector<int>{4});
    CHECK(groups[2].vecIndex == QVector<int>{5});
    const QVector<CheckItemGroup> withMiss = groupCheckItems({inst("宽度", 13.9, 11, 13, false, 0), inst("宽度", std::nan(""), 11, 13, false, 1)}, QString());
    REQUIRE(withMiss.size() == 1);
    CHECK(withMiss[0].nWorst == 1);   // 缺值比超限更差
    CHECK(groupCheckItems(vec, QStringLiteral("找圆")).size() == 2);   // 按节点过滤
    CHECK(instanceTag(vec[0]) == QStringLiteral("#1"));
    CHECK(instanceTag(vec[4]).isEmpty());
    // 一样差：取先出现的
    const QVector<CheckItemGroup> tie = groupCheckItems({inst("宽度", 13.5, 11, 13, false, 0), inst("宽度", 13.5, 11, 13, false, 1)}, QString());
    REQUIRE(tie.size() == 1);
    CHECK(tie[0].nWorst == 0);
    // 组里第一个不合格时，合格折叠行的双击指向第一个合格的（不是组里第一个）
    const auto rows = checkItemRows({inst("宽度", 13.5, 11, 13, false, 0), inst("宽度", 12.0, 11, 13, true, 1)}, QString());
    REQUIRE(rows.size() == 2);
    CHECK(rows[1].nItemIndex == 1);
}

TEST_CASE("⑤b P3c 本件同组的实测范围（改限小窗「本件 3 个 10.5 ~ 13.5」）：缺值不算；不是逐个的只有它自己") {
    const QVector<abi::CheckItem> vec{inst("宽度", 12.0, 11, 13, true, 0), inst("宽度", 13.5, 11, 13, false, 1), inst("宽度", std::nan(""), 11, 13, false, 2),
                                      inst("宽度", 10.5, 11, 13, false, 3), inst("高度", 5.0, 4, 6, true, 0), item("找圆", "外径", 402.1, 385, 420, true)};
    const ItemSpread s = itemSpread(vec, vec[1]);
    CHECK(s.n == 4);
    CHECK(s.nValid == 3);
    CHECK(s.dLo == 10.5);
    CHECK(s.dHi == 13.5);
    CHECK(s.dMedian == 12.0);   // 20260928 ZJH ⑤b P3d：判定页「±」按本件中位数（有值的 10.5 / 12 / 13.5）
    const ItemSpread sEven = itemSpread({inst("宽度", 14.0, 11, 13, false, 0), inst("宽度", 11.0, 11, 13, true, 1), inst("宽度", 13.0, 11, 13, true, 2),
                                         inst("宽度", 12.0, 11, 13, true, 3)}, inst("宽度", 12.0, 11, 13, true, 3));
    CHECK(sEven.dMedian == 12.5);   // 偶数个：中间两个的平均
    const ItemSpread sPlain = itemSpread(vec, vec[5]);
    CHECK(sPlain.n == 1);
    CHECK(sPlain.nValid == 1);
    CHECK(sPlain.dLo == 402.1);
}

TEST_CASE("⑤b P3b 预览条摘要：不是逐个的「名 值 判定」；逐个都合格「宽度（3 个）11.9 ~ 12.4 mm OK」；有不合格「宽度（2 个）最差 #2 — NG」") {
    CHECK(checkItemSummary({item("找圆", "外径", 402.1, 385, 420, true, "mm")}, QString()) == QStringLiteral("外径 402.1 mm OK"));
    CHECK(checkItemSummary({inst("宽度", 12.4, 11, 13, true, 0), inst("宽度", 11.9, 11, 13, true, 1), inst("宽度", 12.1, 11, 13, true, 2)}, QString())
          == QStringLiteral("宽度（3 个）11.9 ~ 12.4 mm OK"));
    CHECK(checkItemSummary({inst("宽度", 13.5, 11, 13, false, 0), inst("宽度", std::nan(""), 11, 13, false, 1)}, QString())
          == QStringLiteral("宽度（2 个）最差 #2 — NG"));
    CHECK(checkItemSummary({item("找圆", "外径", 402.1, 385, 420, true, "mm"), inst("宽度", 13.5, 11, 13, false, 0)}, QString())
          == QStringLiteral("外径 402.1 mm OK · 宽度（1 个）最差 #1 13.5 mm NG"));
    CHECK(checkItemSummary({}, QString()).isEmpty());
}
