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
    // （只看 !bOk）也会走到 NG，钉不住 checkItemRows() 真正的安全网。GeoCalcTool::run 的 intersect 分支（求交点
    // 用 dValue=1.0 而不是恒 NaN，注释原话就是为了不撞上这条规则）与 OcrTool::run 的 Ruling 35 那段（charCount==0 时干脆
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

// ============================================================================
// 20260929 ZJH 一个根因一行红（⑤b 验收改进项，用户 09-29 确认，先红后绿）：跑成了的节点（状态 Ok / NotFound）带的原因是在解释检查项，
// 不另起红底「失败」行——挂到它解释的那一行上；与原因同一句说明的缺值项（匹配未找到时的「分数」）收进同一行；
// 没有不合格项时按节点结论分「NG」与中性「说明」；真失败照旧一行「失败」，并把它没量出来的缺值项收进来
// ============================================================================
namespace {
// 20260929 ZJH 节点原因：缺省 = 跑成了（Ok）、本节点判不合格
NodeError reasonOf(const char* szNode, const QString& strWhy, abi::ToolStatus status = abi::ToolStatus::Ok, bool bNodeOk = false) {
    NodeError e;
    e.strNode = QString::fromUtf8(szNode);
    e.strError = strWhy;
    e.status = status;
    e.bNodeOk = bNodeOk;
    return e;
}
// 20260929 ZJH 红的行（不合格或缺值）有几行
int redRows(const QVector<CheckItemRow>& rows) {
    int n = 0;
    for (const CheckItemRow& r : rows) {
        if (r.state != CheckRowState::Ok) ++n;
    }
    return n;
}
// 20260929 ZJH 判定列写「失败」的行有几行
int failRows(const QVector<CheckItemRow>& rows) {
    int n = 0;
    for (const CheckItemRow& r : rows) {
        if (r.strVerdict == QStringLiteral("失败")) ++n;
    }
    return n;
}
}   // namespace

TEST_CASE("一个根因一行红：空盘（穴位模式）——分数缺值收进「有料穴数」那一行，不另起「失败」行，序号照旧连续") {
    const QString strWhy = QStringLiteral("未找到（minScore=0.5）");
    abi::CheckItem sc = item("找件", "分数", std::nan(""), 0.5, 1e9, false);
    sc.strNote = strWhy;   // 匹配算子未找到时给分数写同一句（P2）
    abi::CheckItem filled = item("找件", "有料穴数", 0, 6, 6, false);
    filled.strNote = QStringLiteral("空：1、2、3、4、5、6 号");
    const abi::CheckItem outside = item("找件", "穴位外", 0, -1e9, 0, true);
    const auto rows = checkTableRows({sc, filled, outside}, {reasonOf("找件", strWhy)}, QString());
    CHECK(redRows(rows) == 1);
    CHECK(failRows(rows) == 0);
    REQUIRE(rows.size() == 2);   // 有料穴数（红）+ 穴位外（合格）
    CHECK(rows[0].strName.startsWith(QStringLiteral("有料穴数")));
    CHECK(rows[0].strName.contains(strWhy));                 // 根因在行上看得见
    CHECK(rows[0].strTip.contains(QStringLiteral("分数")));  // 收进来的项在悬停提示里
    CHECK(rows[0].nItemIndex == 1);                          // 双击改限仍指向「有料穴数」
    CHECK(rows[0].strIndex == QStringLiteral("1"));
    CHECK(rows[1].strIndex == QStringLiteral("2"));
}

TEST_CASE("一个根因一行红：空盘（变长）——分数缺值收进「个数」那一行") {
    const QString strWhy = QStringLiteral("未找到（minScore=0.5）");
    abi::CheckItem sc = item("找件", "分数", std::nan(""), 0.5, 1e9, false);
    sc.strNote = strWhy;
    const auto rows = checkTableRows({sc, item("找件", "个数", 0, 1, 1e9, false)}, {reasonOf("找件", strWhy)}, QString());
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strName.startsWith(QStringLiteral("个数")));
    CHECK(rows[0].strName.contains(strWhy));
    CHECK(rows[0].strVerdict == QStringLiteral("NG"));
}

TEST_CASE("一个根因一行红：逐个检测里 3 号穴量不到边——只剩「3 号穴 宽度」一行红，原因挂它的提示，不另起「失败」行") {
    QVector<abi::CheckItem> vec;
    for (int k = 0; k < 6; ++k) {
        abi::CheckItem ci = inst("宽度", k == 2 ? std::nan("") : 80.0, 70, 90, k != 2, k);
        ci.bCavity = true;
        vec << ci;
    }
    const auto rows = checkTableRows(vec, {reasonOf("卡尺", QStringLiteral("3 号穴 量不到边对（threshold=20）"))}, QString());
    CHECK(redRows(rows) == 1);
    CHECK(failRows(rows) == 0);
    REQUIRE(rows.size() == 2);   // 「3 号穴 宽度」+「宽度（其余 5 个合格）」
    CHECK(rows[0].strName == QStringLiteral("3 号穴 宽度"));   // 逐个的行照 ⑤b 原样，不拼原因
    CHECK(rows[0].strTip.contains(QStringLiteral("量不到边对")));
}

TEST_CASE("一个根因一行红：普通卡尺量不到边——缺值行带上原因，一行") {
    const auto rows = checkTableRows({item("卡尺", "宽度", std::nan(""), 70, 90, false)},
                                     {reasonOf("卡尺", QStringLiteral("量不到边对（threshold=20）"))}, QString());
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strName.startsWith(QStringLiteral("宽度")));
    CHECK(rows[0].strName.contains(QStringLiteral("量不到边对（threshold=20）")));
    CHECK(rows[0].state == CheckRowState::Missing);
    CHECK(rows[0].strVerdict == QStringLiteral("NG"));
    // 状态 NotFound（逐个检测合并出来的「跑成了、业务上没找到」）同样算跑成了
    const auto nf = checkTableRows({item("卡尺", "宽度", std::nan(""), 70, 90, false)},
                                   {reasonOf("卡尺", QStringLiteral("量不到边对（threshold=20）"), abi::ToolStatus::NotFound)}, QString());
    REQUIRE(nf.size() == 1);
    CHECK(nf[0].strVerdict == QStringLiteral("NG"));
    CHECK(nf[0].strName.contains(QStringLiteral("量不到边对")));
}

TEST_CASE("一个根因一行红：部分缺料 + 与之无关的提示——提示只挂悬停、不拼进「有料穴数」那一行的名字") {
    abi::CheckItem filled = item("找件", "有料穴数", 5, 6, 6, false);
    filled.strNote = QStringLiteral("空：5 号");
    const auto rows = checkTableRows({item("找件", "分数", 0.92, 0.5, 1e9, true), filled},
                                     {reasonOf("找件", QStringLiteral("穴位容差 150 大于相邻穴间距的一半，按 120 算"))}, QString());
    CHECK(redRows(rows) == 1);
    REQUIRE(rows.size() == 2);
    CHECK(rows[1].strName == QStringLiteral("有料穴数"));                  // 名字不拼提示
    CHECK(rows[1].strTip.contains(QStringLiteral("空：5 号")));            // 自带说明挂提示
    CHECK(rows[1].strTip.contains(QStringLiteral("穴位容差 150")));        // 提示挂提示
}

TEST_CASE("一个根因一行红：判定缺字段 + 另一条超差——两个根因两行，原因挂在缺值那行、不挂到超差那行") {
    const auto rows = checkTableRows({item("判定", "规则1 高度", std::nan(""), 10, 20, false), item("判定", "规则2 宽度", 95, 70, 90, false)},
                                     {reasonOf("判定", QStringLiteral("缺字段：高度.value"))}, QString());
    CHECK(redRows(rows) == 2);
    CHECK(failRows(rows) == 0);
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strName.contains(QStringLiteral("缺字段：高度.value")));
    CHECK(rows[1].strName == QStringLiteral("规则2 宽度"));
}

TEST_CASE("一个根因一行红：判定「没有可判的项」——跑成了、判不合格：一行 NG（不是「失败」）") {
    const auto rows = checkTableRows({}, {reasonOf("判定", QStringLiteral("逐个检测的「找件」一个都没找到，没有可判的项"))}, QString());
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strName == QStringLiteral("判定：逐个检测的「找件」一个都没找到，没有可判的项"));
    CHECK(rows[0].strVerdict == QStringLiteral("NG"));
    CHECK(rows[0].state == CheckRowState::Ng);
    CHECK(rows[0].nItemIndex == -1);
}

TEST_CASE("一个根因一行红：节点合格只带提示（容差被钳住）——中性「说明」行，不标红") {
    const auto rows = checkTableRows({item("找件", "有料穴数", 6, 6, 6, true)},
                                     {reasonOf("找件", QStringLiteral("穴位容差 150 大于相邻穴间距的一半，按 120 算"), abi::ToolStatus::Ok, true)},
                                     QString());
    CHECK(redRows(rows) == 0);
    REQUIRE(rows.size() == 2);
    CHECK(rows[1].strName.startsWith(QStringLiteral("找件：穴位容差")));
    CHECK(rows[1].strVerdict == QStringLiteral("说明"));
    CHECK(rows[1].state == CheckRowState::Ok);
}

TEST_CASE("一个根因一行红：算子真失败——一行「失败」，它没量出来的缺值项收进这一行") {
    const auto rows = checkTableRows({item("卡尺", "宽度", std::nan(""), 70, 90, false), item("找圆", "外径", 402.1, 385, 420, true)},
                                     {reasonOf("卡尺", QStringLiteral("没有输入图：预处理.image"), abi::ToolStatus::BadInput)}, QString());
    CHECK(redRows(rows) == 1);
    REQUIRE(rows.size() == 2);   // 外径（合格）+ 卡尺失败
    CHECK(rows[0].strName == QStringLiteral("外径"));
    CHECK(rows[1].strName == QStringLiteral("卡尺：没有输入图：预处理.image"));
    CHECK(rows[1].strVerdict == QStringLiteral("失败"));
    CHECK(rows[1].strTip.contains(QStringLiteral("宽度")));
    CHECK(rows[1].strIndex == QStringLiteral("2"));
}

TEST_CASE("一个根因一行红：缺值项自带另一句说明（不在节点原因里）——各算各的，那一行留着、说明挂提示") {
    abi::CheckItem hole = item("找圆", "孔径", std::nan(""), 10, 12, false);
    hole.strNote = QStringLiteral("拟合点不足（3 < 5）");
    const auto rows = checkTableRows({hole, item("找圆", "圆度", std::nan(""), 0.9, 1e9, false)},
                                     {reasonOf("找圆", QStringLiteral("边缘点太少"))}, QString());
    CHECK(redRows(rows) == 2);
    CHECK(failRows(rows) == 0);
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strName == QStringLiteral("孔径"));
    CHECK(rows[0].strTip.contains(QStringLiteral("拟合点不足")));
    CHECK(rows[1].strName.startsWith(QStringLiteral("圆度")));
    CHECK(rows[1].strName.contains(QStringLiteral("边缘点太少")));
}

TEST_CASE("一个根因一行红：「未判」行照旧；按节点过滤只动这个节点") {
    NodeError nj = reasonOf("判定", QStringLiteral("判定已停用（未运行）"), abi::ToolStatus::Skipped);
    nj.bNotJudged = true;
    const auto rows = checkTableRows({item("卡尺", "宽度", std::nan(""), 70, 90, false)},
                                     {reasonOf("卡尺", QStringLiteral("量不到边对（threshold=20）")), nj}, QString());
    REQUIRE(rows.size() == 2);
    CHECK(rows[1].strVerdict == QStringLiteral("未判"));
    CHECK(rows[1].bNotJudged);    // 20261028 ZJH P3 终审：行上记着「未判」标志（检查项表的红描边胶囊按它认）
    CHECK_FALSE(rows[0].bNotJudged);   // 20261028 ZJH 量不到的失败行不是未判
    const auto only = checkTableRows({item("卡尺", "宽度", std::nan(""), 70, 90, false), item("找圆", "外径", 402.1, 385, 420, true)},
                                     {reasonOf("卡尺", QStringLiteral("量不到边对（threshold=20）"))}, QStringLiteral("找圆"));
    REQUIRE(only.size() == 1);
    CHECK(only[0].strName == QStringLiteral("外径"));
}

// ============================================================================
// 20260929 ZJH P5d-2（表达式判定 裁定 P5-l / P5-o，先红后绿）：检查项表的「提示」一态——合格且标了提示的项琥珀底、判定写「提示」；
// 算不出的提示项（值 NaN）也写「提示」不写「NG」；NG 压过提示；逐个的组里提示算合格（结论不变）但逐个展开、不折进「合格」、
// 不进实测范围、不当最差，摘要带「N 个提示」；一个根因一行红的分类里提示行不算不合格行
// ============================================================================
namespace {
// 20260929 ZJH 提示项：合格且标了提示
abi::CheckItem warnOf(abi::CheckItem ci) {
    ci.bOk = true;
    ci.bWarn = true;
    return ci;
}
}   // namespace

TEST_CASE("P5d 检查项表：提示项琥珀一态、判定写「提示」——越限的值照写、算不出的值写破折号也是「提示」；NG 压过提示；没标提示的照旧") {
    abi::CheckItem nan = warnOf(item("计算", "算不出", std::nan(""), -1e9, 1e9, true));
    nan.strNote = QStringLiteral("除数为 0");
    abi::CheckItem both = item("计算", "两者", 0.8, -1e9, 0.5, false);
    both.bWarn = true;   // 不合格又标了提示：NG 压过提示
    const auto rows = checkItemRows({warnOf(item("计算", "偏移", 0.8, -1e9, 0.5, true, "mm")), nan, both, item("计算", "间距", 3, 0, 5, true)}, QString());
    REQUIRE(rows.size() == 4);
    CHECK(rows[0].state == CheckRowState::Warn);
    CHECK(rows[0].strVerdict == QStringLiteral("提示"));
    CHECK(rows[0].strValue == QStringLiteral("0.8 mm"));
    CHECK(rows[0].strRange == QStringLiteral("≤ 0.5 mm"));
    CHECK(rows[1].state == CheckRowState::Warn);          // 算不出的提示也是提示，不是缺值 NG
    CHECK(rows[1].strVerdict == QStringLiteral("提示"));
    CHECK(rows[1].strValue == QStringLiteral("—"));
    CHECK(rows[2].state == CheckRowState::Ng);
    CHECK(rows[2].strVerdict == QStringLiteral("NG"));
    CHECK(rows[3].state == CheckRowState::Ok);
    CHECK(rows[3].strVerdict == QStringLiteral("OK"));
    // 预览条摘要（不是逐个的）：「名 值 判定」同一口径
    CHECK(checkItemSummary({warnOf(item("计算", "偏移", 0.8, -1e9, 0.5, true, "mm"))}, QString()) == QStringLiteral("偏移 0.8 mm 提示"));
}

TEST_CASE("P5d 检查项表：逐个的组里提示算合格但逐个展开（不折进合格、不进实测范围、不当最差）；摘要带「N 个提示」") {
    const QVector<abi::CheckItem> vec{inst("宽度", 12.0, 11, 13, true, 0), warnOf(inst("宽度", 13.2, 11, 13, true, 1)), inst("宽度", 12.2, 11, 13, true, 2)};
    const QVector<CheckItemGroup> groups = groupCheckItems(vec, QString());
    REQUIRE(groups.size() == 1);
    CHECK(groups[0].nOk == 3);          // 提示也算合格（结论不变）
    CHECK(groups[0].nWarn == 1);
    CHECK(groups[0].nWorst == -1);      // 提示不是不合格，不当最差
    CHECK(groups[0].dLo == 12.0);
    CHECK(groups[0].dHi == 12.2);       // 合格的实测范围不含提示项
    const auto rows = checkItemRows(vec, QString());
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strName == QStringLiteral("#2 宽度"));
    CHECK(rows[0].state == CheckRowState::Warn);
    CHECK(rows[0].nItemIndex == 1);
    CHECK(rows[1].strName == QStringLiteral("宽度（其余 2 个合格）"));
    CHECK(rows[1].strValue == QStringLiteral("12 ~ 12.2 mm"));
    CHECK(rows[1].nItemIndex == 0);
    CHECK(checkItemSummary(vec, QString()) == QStringLiteral("宽度（3 个）12 ~ 12.2 mm OK，1 个提示"));
    // 提示排在前面：实测范围照样从第一个干净合格的起算
    const QVector<abi::CheckItem> warnFirst{warnOf(inst("宽度", 13.2, 11, 13, true, 0)), inst("宽度", 12.0, 11, 13, true, 1), inst("宽度", 12.2, 11, 13, true, 2)};
    CHECK(groupCheckItems(warnFirst, QString()).first().dLo == 12.0);
    CHECK(groupCheckItems(warnFirst, QString()).first().dHi == 12.2);
    // 算不出的提示（NaN）也不当最差
    const QVector<abi::CheckItem> nan{inst("宽度", 12.0, 11, 13, true, 0), warnOf(inst("宽度", std::nan(""), 11, 13, true, 1))};
    CHECK(groupCheckItems(nan, QString()).first().nWorst == -1);
    CHECK(groupCheckItems(nan, QString()).first().nOk == 2);
    // 有不合格时最差照旧点名不合格的那个（提示离限值再远也不当最差）
    const QVector<abi::CheckItem> ng{warnOf(inst("宽度", 20.0, 11, 13, true, 0)), inst("宽度", 13.5, 11, 13, false, 1)};
    CHECK(groupCheckItems(ng, QString()).first().nWorst == 1);
    CHECK(checkItemSummary(ng, QString()) == QStringLiteral("宽度（2 个）最差 #2 13.5 mm NG"));
    // 全是提示：没有合格范围可写，也没有「合格」折叠行
    const QVector<abi::CheckItem> all{warnOf(inst("宽度", 13.2, 11, 13, true, 0)), warnOf(inst("宽度", 13.4, 11, 13, true, 1))};
    CHECK(checkItemSummary(all, QString()) == QStringLiteral("宽度（2 个）2 个提示"));
    const auto rowsAll = checkItemRows(all, QString());
    REQUIRE(rowsAll.size() == 2);
    CHECK(rowsAll[0].state == CheckRowState::Warn);
    CHECK(rowsAll[1].state == CheckRowState::Warn);
}

TEST_CASE("P5d 一个根因一行红：提示行不算不合格行——不当代表行、不收、节点原因不挂上去") {
    // 计算节点：NG 级「比值」算不出（原因 = R，说明同 R），提示级「偏移」越限
    const QString strWhy = QStringLiteral("「比值」：第 1 行第 12 列：除数为 0");
    abi::CheckItem ratio = item("计算", "比值", std::nan(""), -1e9, 1e9, false);
    ratio.strNote = strWhy;
    const auto rows = checkTableRows({warnOf(item("计算", "偏移", 0.8, -1e9, 0.5, true)), ratio}, {reasonOf("计算", strWhy)}, QString());
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strName == QStringLiteral("偏移"));
    CHECK(rows[0].state == CheckRowState::Warn);
    CHECK(rows[0].strTip.isEmpty());                      // 节点原因不挂到提示行上
    CHECK(rows[1].strName.startsWith(QStringLiteral("比值")));
    CHECK(rows[1].strTip.contains(QStringLiteral("除数为 0")));
    // 只有提示（算不出、自带说明）、节点合格而另带一句提示性原因：提示行不当代表行，照旧出中性「说明」行
    abi::CheckItem w = warnOf(item("找件", "偏移", std::nan(""), -1e9, 0.5, true));
    w.strNote = QStringLiteral("除数为 0");
    const auto only = checkTableRows({w}, {reasonOf("找件", QStringLiteral("穴位容差 150 大于相邻穴间距的一半，按 120 算"), abi::ToolStatus::Ok, true)}, QString());
    REQUIRE(only.size() == 2);
    CHECK(only[0].state == CheckRowState::Warn);
    CHECK(only[0].strTip == QStringLiteral("除数为 0"));   // 只有它自己的说明
    CHECK(only[1].strVerdict == QStringLiteral("说明"));
}
