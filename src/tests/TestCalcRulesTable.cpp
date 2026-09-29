// 20260929 ZJH P5e-2（设计 docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md §1 P5e、裁定 P5-p … P5-s，先红后绿）：
// 计算节点「规则」页的纯逻辑——JSON ↔ 行（没认得的键原样带回、表格装不下的交给原文编辑）、逐行检查（与计算节点同一份解析，指到栏与出错位置）、
// 行列 → 下标、插入引用、试算栏（读上一轮本节点的检查项）、按检查项名改上下限
#include <doctest/doctest.h>
#include "CalcRulesTable.h"
#include "CheckItem.h"
#include "Expr.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>
#include <limits>
#include <string>

using namespace quartz;
using namespace quartz::ui;

TEST_CASE("P5e 规则表: JSON ↔ 行往返——上下限空 = 不限、哨兵写空、级别提示、单位、没认得的键原样带回；空串与空表") {
    QVector<RuleRow> rows;
    QString strErr;
    REQUIRE(rowsFromJson(QString::fromUtf8(R"js([{"name": "间距", "expr": "{卡尺2.x} - {卡尺1.x}", "min": 0, "max": 5, "unit": "mm", "note": "客户图纸 3.2"},
                                                 {"name": "偏移", "expr": "{找圆.x}", "max": 1e9, "min": -0.5, "level": "Warn"}])js"), &rows, &strErr));
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strName == QStringLiteral("间距"));
    CHECK(rows[0].strExpr == QStringLiteral("{卡尺2.x} - {卡尺1.x}"));
    CHECK(rows[0].strMin == QStringLiteral("0"));
    CHECK(rows[0].strMax == QStringLiteral("5"));
    CHECK(rows[0].strUnit == QStringLiteral("mm"));
    CHECK_FALSE(rows[0].bWarn);
    CHECK(rows[0].objRest.value(QStringLiteral("note")).toString() == QStringLiteral("客户图纸 3.2"));
    CHECK(rows[1].strMax.isEmpty());                      // 哨兵 = 不限，格子里写空
    CHECK(rows[1].strMin == QStringLiteral("-0.5"));
    CHECK(rows[1].bWarn);
    // 往返：转回 JSON 再拆，内容一样；没认得的键还在；NG 不写 level、空上下限不写
    const QString strBack = rowsToJson(rows);
    QVector<RuleRow> rows2;
    REQUIRE(rowsFromJson(strBack, &rows2, &strErr));
    REQUIRE(rows2.size() == 2);
    CHECK(rows2[0].objRest.value(QStringLiteral("note")).toString() == QStringLiteral("客户图纸 3.2"));
    CHECK(rows2[1].strMax.isEmpty());
    CHECK(rows2[1].bWarn);
    const QJsonArray arr = QJsonDocument::fromJson(strBack.toUtf8()).array();
    REQUIRE(arr.size() == 2);
    CHECK_FALSE(arr[0].toObject().contains(QStringLiteral("level")));
    CHECK(arr[0].toObject().value(QStringLiteral("min")).toDouble() == 0.0);
    CHECK(arr[0].toObject().value(QStringLiteral("min")).isDouble());   // 数写成数，不是文字
    CHECK_FALSE(arr[1].toObject().contains(QStringLiteral("max")));
    CHECK(arr[1].toObject().value(QStringLiteral("level")).toString() == QStringLiteral("Warn"));
    CHECK_FALSE(arr[1].toObject().contains(QStringLiteral("unit")));   // 空单位不写
    // 空串 = 没有规则；空表写成「[]」
    REQUIRE(rowsFromJson(QString(), &rows, &strErr));
    CHECK(rows.isEmpty());
    CHECK(rowsToJson({}) == QStringLiteral("[]"));
    // 上下限不是数：原样写成文字（解析那头报「要是数」），不悄悄丢掉
    RuleRow bad;
    bad.strName = QStringLiteral("甲");
    bad.strExpr = QStringLiteral("1");
    bad.strMin = QStringLiteral("abc");
    CHECK(QJsonDocument::fromJson(rowsToJson({bad}).toUtf8()).array()[0].toObject().value(QStringLiteral("min")).toString() == QStringLiteral("abc"));
}

TEST_CASE("P5e 规则表: 表格装不下的原文不拆——整段坏 / 不是数组 / 某条不是对象 / 名字不是文字 / 级别拼错：返回假、说明，不交半张表") {
    for (const char* sz : {"[{\"name\": ", "{\"name\": \"a\"}", "[3]", "[{\"name\": 5, \"expr\": \"1\"}]",
                           "[{\"name\": \"a\", \"expr\": \"1\", \"level\": \"warn\"}]", "[{\"name\": \"a\", \"expr\": \"1\"}, 3]"}) {
        const std::string strCase = sz;
        INFO("原文: " << strCase);
        QVector<RuleRow> rows{RuleRow{}};
        QString strErr;
        CHECK_FALSE(rowsFromJson(QString::fromUtf8(sz), &rows, &strErr));
        CHECK_FALSE(strErr.isEmpty());
        CHECK(rows.isEmpty());
    }
}

TEST_CASE("P5e 规则表: 逐行检查与计算节点同一份解析——指到栏、表达式语法错给出错位置；名字重复 / 上下限不是数 / 下限大于上限；全对才算全对") {
    QVector<RuleRow> rows(4);
    rows[0].strName = QStringLiteral("间距");
    rows[0].strExpr = QStringLiteral("{卡尺2.x} - {卡尺1.x}");
    rows[0].strMin = QStringLiteral("0");
    rows[0].strMax = QStringLiteral("5");
    rows[1].strName = QStringLiteral("坏");
    rows[1].strExpr = QStringLiteral("abs({卡尺1.x} +)");
    rows[2].strName = QStringLiteral("间距");                 // 名字重复
    rows[2].strExpr = QStringLiteral("1");
    rows[2].strMin = QStringLiteral("a");                     // 下限不是数
    rows[3].strName = QStringLiteral("反");
    rows[3].strExpr = QStringLiteral("1");
    rows[3].strMin = QStringLiteral("5");
    rows[3].strMax = QStringLiteral("1");                     // 下限大于上限
    const QVector<RowCheck> c = checkRows(rows);
    REQUIRE(c.size() == 4);
    CHECK(c[0].ok());
    REQUIRE(c[1].vecColumns.size() == 1);
    CHECK(c[1].vecColumns[0] == kRuleColExpr);
    CHECK(c[1].strText.contains(QStringLiteral("第 2 条规则「坏」")));   // 与计算节点运行时报的同一句
    expr::Error e;
    REQUIRE(!expr::compile(rows[1].strExpr, &e));
    CHECK(c[1].nExprPos == e.nCol - 1);                       // 一行的表达式：列 - 1
    CHECK(c[1].nExprPos > 0);
    REQUIRE(c[2].vecColumns.size() == 2);
    CHECK(c[2].vecColumns[0] == kRuleColName);                // 主要的那一栏按解析报的先后
    CHECK(c[2].vecColumns[1] == kRuleColMin);
    CHECK(c[2].strText.contains(QStringLiteral("重复")));
    CHECK(c[2].nExprPos == -1);
    CHECK(c[3].vecColumns == QVector<int>{kRuleColMin});
    CHECK(c[3].strText.contains(QStringLiteral("大于上限")));
    CHECK_FALSE(allRowsOk(c));
    CHECK(allRowsOk(checkRows({rows[0]})));
    CHECK(allRowsOk(checkRows({})));
    // 刚点「添加」的空行：缺名字、缺表达式
    const QVector<RowCheck> cEmpty = checkRows({RuleRow{}});
    REQUIRE(cEmpty.size() == 1);
    CHECK(cEmpty[0].vecColumns.contains(kRuleColName));
    CHECK(cEmpty[0].vecColumns.contains(kRuleColExpr));
    CHECK_FALSE(allRowsOk(cEmpty));
}

TEST_CASE("P5e 规则表: 表达式行列 → 下标（多行、中文一个字一列、越界夹到末尾）；光标处插入引用、光标挪到引用之后") {
    CHECK(exprOffset(QStringLiteral("abc"), 1, 1) == 0);
    CHECK(exprOffset(QStringLiteral("abc"), 1, 3) == 2);
    CHECK(exprOffset(QStringLiteral("ab\ncd"), 2, 2) == 4);
    CHECK(exprOffset(QStringLiteral("中文x"), 1, 3) == 2);
    CHECK(exprOffset(QStringLiteral("ab"), 5, 9) == 2);       // 越界夹到末尾
    int nCur = -1;
    CHECK(insertReference(QStringLiteral("abs() > 1"), 4, QStringLiteral("卡尺 2"), QStringLiteral("x"), &nCur) == QStringLiteral("abs({卡尺 2.x}) > 1"));
    CHECK(nCur == 4 + 8);                                     // 「{卡尺 2.x}」8 个字
    CHECK(insertReference(QString(), 99, QStringLiteral("A"), QStringLiteral("b"), &nCur) == QStringLiteral("{A.b}"));
    CHECK(nCur == 5);
    CHECK(insertReference(QStringLiteral("x"), -3, QStringLiteral("A"), QStringLiteral("b"), &nCur) == QStringLiteral("{A.b}x"));
    CHECK(nCur == 5);
    CHECK(ruleItemName(RuleRow{}, 2) == QStringLiteral("规则3"));
    RuleRow named;
    named.strName = QStringLiteral(" 间距 ");
    CHECK(ruleItemName(named, 0) == QStringLiteral("间距"));   // 与计算节点一样去首尾空白
}

TEST_CASE("P5e 规则表: 试算栏读上一轮本节点的检查项——按名对（没名字的对「规则k」）、OK / NG / 提示（NG 压过提示）、算不出写「—」带原因、跑了没这一条是不适用、没跑是「—」") {
    QVector<RuleRow> rows(5);
    rows[0].strName = QStringLiteral("间距");
    rows[1].strName = QStringLiteral("偏移");
    rows[3].strName = QStringLiteral("算不出");
    rows[4].strName = QStringLiteral("B 支");
    abi::CheckItem a;
    a.strName = QStringLiteral("间距");
    a.dValue = 3.25;
    a.strUnit = QStringLiteral("mm");
    a.bOk = true;
    abi::CheckItem b;
    b.strName = QStringLiteral("偏移");
    b.dValue = 0.8;
    b.bOk = true;
    b.bWarn = true;
    abi::CheckItem c3;
    c3.strName = QStringLiteral("规则3");
    c3.dValue = 9.0;
    c3.bOk = false;
    abi::CheckItem d;
    d.strName = QStringLiteral("算不出");
    d.dValue = std::numeric_limits<double>::quiet_NaN();
    d.bOk = false;
    d.strNote = QStringLiteral("「算不出」：第 1 行第 9 列：除数为 0");
    QHash<QString, QVariantList> map;
    map.insert(QStringLiteral("计算.items"), abi::checkItemsToList({a, b, c3, d}));
    const QVector<RuleTrialCell> cells = trialCells(rows, QStringLiteral("计算"), map);
    REQUIRE(cells.size() == 5);
    CHECK(cells[0].strValue == QStringLiteral("3.25 mm"));
    CHECK(cells[0].strVerdict == QStringLiteral("OK"));
    CHECK(cells[0].nTone == 1);
    CHECK(cells[1].strVerdict == QStringLiteral("提示"));
    CHECK(cells[1].nTone == 3);
    CHECK(cells[2].strValue == QStringLiteral("9"));          // 没名字的对「规则3」
    CHECK(cells[2].strVerdict == QStringLiteral("NG"));
    CHECK(cells[2].nTone == 2);
    CHECK(cells[3].strValue == QStringLiteral("—"));
    CHECK(cells[3].strVerdict == QStringLiteral("NG"));
    CHECK(cells[3].strTip.contains(QStringLiteral("除数为 0")));
    CHECK(cells[4].strVerdict == QStringLiteral("不适用"));
    CHECK(cells[4].nTone == 0);
    // 没跑过 / 别的节点的结果：全「—」
    const QVector<RuleTrialCell> none = trialCells(rows, QStringLiteral("计算"), {});
    REQUIRE(none.size() == 5);
    CHECK(none[0].strVerdict == QStringLiteral("—"));
    CHECK(none[0].strValue == QStringLiteral("—"));
    CHECK(trialCells(rows, QStringLiteral("别的"), map)[0].strVerdict == QStringLiteral("—"));
    // NG 压过提示
    abi::CheckItem both = b;
    both.bOk = false;
    QHash<QString, QVariantList> mapBoth;
    mapBoth.insert(QStringLiteral("计算.items"), abi::checkItemsToList({both}));
    CHECK(trialCells(rows, QStringLiteral("计算"), mapBoth)[1].strVerdict == QStringLiteral("NG"));
}

TEST_CASE("P5e 规则表: 按检查项名改上下限——写回那一条的 min / max、哨兵删键、没认得的键留着、别的条不动；没有这一条 / 原文坏了返回假") {
    const QString strJson = QString::fromUtf8(R"js([{"name": "间距", "expr": "1", "min": 0, "max": 5, "note": "x"}, {"expr": "2", "max": 3}])js");
    QString strOut;
    QString strErr;
    REQUIRE(setRuleLimits(strJson, QStringLiteral("间距"), 0.5, 4.5, &strOut, &strErr));
    QVector<RuleRow> rows;
    REQUIRE(rowsFromJson(strOut, &rows, &strErr));
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strMin == QStringLiteral("0.5"));
    CHECK(rows[0].strMax == QStringLiteral("4.5"));
    CHECK(rows[0].objRest.value(QStringLiteral("note")).toString() == QStringLiteral("x"));
    CHECK(rows[1].strMax == QStringLiteral("3"));            // 别的条不动
    REQUIRE(setRuleLimits(strJson, QStringLiteral("规则2"), -1e9, 2.5, &strOut, &strErr));   // 没名字的按「规则k」
    REQUIRE(rowsFromJson(strOut, &rows, &strErr));
    REQUIRE(rows.size() == 2);
    CHECK(rows[1].strMin.isEmpty());
    CHECK(rows[1].strMax == QStringLiteral("2.5"));
    REQUIRE(setRuleLimits(strJson, QStringLiteral("间距"), -1e9, 1e9, &strOut, &strErr));   // 两边都不限：删键
    const QJsonObject o0 = QJsonDocument::fromJson(strOut.toUtf8()).array()[0].toObject();
    CHECK_FALSE(o0.contains(QStringLiteral("min")));
    CHECK_FALSE(o0.contains(QStringLiteral("max")));
    CHECK_FALSE(setRuleLimits(strJson, QStringLiteral("没有"), 0, 1, &strOut, &strErr));
    CHECK(strErr.contains(QStringLiteral("没有")));
    CHECK_FALSE(setRuleLimits(QStringLiteral("[{"), QStringLiteral("间距"), 0, 1, &strOut, &strErr));
}
