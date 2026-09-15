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
