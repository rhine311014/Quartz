// 20260929 ZJH P5a（设计 docs/superpowers/specs/2026-09-29-quartz-p5-expression-calc-design.md §2，先红后绿）：表达式引擎——
// 字面量、优先级 / 结合性、短路、类型、引用（节点名带点 / 空格、列表、下标、汇总、缺值、不适用）、函数、
// 语法错与求值错的行列、引用抽取与改名跟随、性能。计划验收「100 条表达式用例」：各表合计见最后一例
#include "Expr.h"
#include <doctest/doctest.h>
#include <QElapsedTimer>
#include <QMap>
#include <QSet>
#include <QVariantMap>
#include <string>

using namespace quartz::expr;

namespace {
// 20260929 ZJH 假结果表：键 = 节点.字段；setSkipped 里的节点这一件不适用（分支没走到）
struct FakeTable {
    QMap<QString, QVariantList> map;
    QSet<QString>               setSkipped;
    Resolver resolver() const {
        return [this](const Reference& ref, QVariantList* pValues, QString*) {
            if (setSkipped.contains(ref.strNode)) return Lookup::Skipped;
            const auto it = map.constFind(ref.strKey);
            if (it == map.constEnd()) return Lookup::Missing;
            *pValues = it.value();
            return Lookup::Found;
        };
    }
};
const FakeTable& table() {
    static const FakeTable s_table = [] {
        FakeTable t;
        t.map.insert(QStringLiteral("卡尺.宽度"), QVariantList{12.5});
        t.map.insert(QStringLiteral("卡尺.左.x"), QVariantList{3.0});      // 节点名带点：「卡尺.左」
        t.map.insert(QStringLiteral("卡尺 2.x"), QVariantList{4.0});       // 节点名带空格：「卡尺 2」
        t.map.insert(QStringLiteral("找圆.半径"), QVariantList{5.0});
        t.map.insert(QStringLiteral("找圆.ok"), QVariantList{true});
        t.map.insert(QStringLiteral("斑点.面积"), QVariantList{10.0, 20.0, 30.0});
        t.map.insert(QStringLiteral("斑点.空"), QVariantList{});
        t.map.insert(QStringLiteral("读码.文字"), QVariantList{QStringLiteral("AB-123")});
        t.map.insert(QStringLiteral("读码.ok"), QVariantList{false});
        t.map.insert(QStringLiteral("整数.n"), QVariantList{qlonglong(7)});
        t.map.insert(QStringLiteral("字典.m"), QVariantList{QVariantMap{{QStringLiteral("a"), 1}}});
        t.setSkipped.insert(QStringLiteral("分支B"));
        return t;
    }();
    return s_table;
}
// 20260929 ZJH 编译 + 求值；语法错按 Error 返回
EvalStatus run(const char* szExpr, Value* pOut, Error* pErr) {
    Error e;
    const ProgramPtr p = compile(QString::fromUtf8(szExpr), &e);
    if (!p) { if (pErr) *pErr = e; return EvalStatus::Error; }
    return p->evaluate(table().resolver(), pOut, pErr);
}
struct NumCase { const char* szExpr; double dWant; };
struct BoolCase { const char* szExpr; bool bWant; };
struct TextCase { const char* szExpr; const char* szWant; };
struct ErrCase { const char* szExpr; int nLine; int nCol; const char* szNeedle; };

const NumCase kNum[] = {
    {"1", 1}, {"1.5", 1.5}, {".5", 0.5}, {"1e-3", 0.001}, {"2E+3", 2000},
    {"1 + 2 * 3", 7}, {"(1 + 2) * 3", 9}, {"10 - 4 - 3", 3}, {"100 / 10 / 5", 2}, {"7 % 3", 1},
    {"-7 % 3", -1}, {"2 ^ 10", 1024}, {"2 ^ 3 ^ 2", 512}, {"-2 ^ 2", -4}, {"2 ^ -1", 0.5},
    {"-(3 - 5)", 2}, {"--3", 3}, {"1 + 2 * 3 ^ 2", 19}, {"(2 + 3) * (4 - 1) / 5", 3}, {"  8   *   0.25  ", 2},
    {"1\n+\n2", 3}, {"abs(-3.5)", 3.5}, {"sqrt(16)", 4}, {"round(2.5)", 3}, {"round(-2.5)", -3},
    {"round(3.14159, 2)", 3.14}, {"round(1234.5678, 0)", 1235}, {"min(3, 1, 2)", 1}, {"max(3, 1, 2)", 3}, {"min({斑点.面积})", 10},
    {"max({斑点.面积}, 25)", 30}, {"sum({斑点.面积})", 60}, {"avg({斑点.面积})", 20}, {"count({斑点.面积})", 3}, {"count({斑点.空})", 0},
    {"count(5)", 1}, {"{卡尺.宽度} * 2", 25}, {"{卡尺.左.x} + {卡尺 2.x}", 7}, {"{ 卡尺.宽度 }", 12.5}, {"{斑点.面积}[2]", 20},
    {"{斑点.面积}[1 + 2]", 30}, {"{卡尺.宽度}[1]", 12.5}, {"{整数.n} + 1", 8}, {"abs({卡尺.左.x} - {卡尺 2.x})", 1}, {"sum({斑点.面积}, {卡尺.宽度})", 72.5},
    {"max(1)", 1}, {"avg(2, 4, {斑点.面积}[3])", 12}, {"round(sqrt(2) * 1000) / 1000", 1.414},
};
const BoolCase kBool[] = {
    {"true", true}, {"false", false}, {"!true", false}, {"!!true", true}, {"1 < 2", true},
    {"2 <= 2", true}, {"3 > 4", false}, {"3 >= 4", false}, {"1 == 1", true}, {"1 != 1", false},
    {"true == false", false}, {"\"a\" == \"a\"", true}, {"'a' != \"b\"", true}, {"1 < 2 && 2 < 3", true}, {"1 > 2 || 2 < 3", true},
    {"true || false && false", true}, {"(true || false) && false", false}, {"{找圆.ok} && {卡尺.宽度} > 10", true}, {"!{读码.ok}", true},
    {"contains({读码.文字}, \"-12\")", true}, {"contains({读码.文字}, \"x\")", false},
    {"regex({读码.文字}, \"^[A-Z]{2}-\\\\d+$\")", true},          // 文字字面量里的 {2} 不是引用；\\d 在表达式里是 \d
    {"regex('abc', 'b')", true}, {"false && {不存在.x} > 1", false}, {"true || 1 / 0 > 1", true}, {"false && {分支B.x} > 1", false},
    {"{卡尺.宽度} == 12.5", true}, {"1 + 1 == 2", true}, {"2 > 1 == true", true}, {"{读码.文字} == 'AB-123'", true},
    {"count({斑点.面积}) == 3 && min({斑点.面积}) >= 10", true},
    {"regex('A1', '\\d')", true},                                   // 认不得的转义原样留着：正则里的 \d 不用写两遍
    {"true == 1 < 2", true},                                         // 比较比相等紧：true == (1 < 2)
};
const TextCase kText[] = {
    {"\"abc\"", "abc"}, {"'it\\'s'", "it's"}, {"\"a\\\\b\"", "a\\b"}, {"\"line\\nnext\"", "line\nnext"}, {"{读码.文字}", "AB-123"},
    {"\"{不是引用}\"", "{不是引用}"}, {"\"tab\\there\"", "tab\there"},
};
const char* const kSkipped[] = {
    "{分支B.x} + 1", "true && {分支B.ok}", "max({分支B.v}, 3)", "{分支B.x}[1]",
};
const ErrCase kCompileErr[] = {
    {"", 1, 1, "空"}, {"   ", 1, 1, "空"}, {"1 +", 1, 4, "缺"}, {"(1 + 2", 1, 7, "右括号"}, {"1 + 2)", 1, 6, "多出来"},
    {"1 = 2", 1, 3, "=="}, {"true & false", 1, 6, "&&"}, {"true | false", 1, 6, "||"}, {"\"abc", 1, 1, "收尾"}, {"{卡尺.宽度", 1, 1, "花括号"},
    {"{}", 1, 1, "空"}, {"{宽度}", 1, 1, "节点.字段"}, {"{卡尺.}", 1, 1, "字段名"}, {"{.x}", 1, 1, "节点名"}, {"foo", 1, 1, "foo"},
    {"foo(1)", 1, 1, "没有函数"}, {"abs(1, 2)", 1, 1, "1 个参数"}, {"round()", 1, 1, "round"}, {"min()", 1, 1, "至少"}, {"1 2", 1, 3, "多出来"},
    {"1 +\n  * 2", 2, 3, "缺"}, {"1.2.3", 1, 4, "多出来"}, {"1e", 1, 1, "指数"}, {"@", 1, 1, "认不得"}, {"{卡尺.宽度}[", 1, 9, "缺"},
    {"{卡尺\n.宽度}", 1, 1, "花括号"}, {"{a{b.c}", 1, 1, "花括号"}, {"{斑点.面积}[2", 1, 10, "方括号"},
    {"abs(", 1, 5, "缺"}, {"true false", 1, 6, "多出来"}, {"(", 1, 2, "缺"}, {")", 1, 1, "缺"}, {"1 +* 2", 1, 4, "缺"},
    {"{a.b}{c.d}", 1, 6, "多出来"}, {"1 < 2 <", 1, 8, "缺"}, {"!", 1, 2, "缺"}, {"round(1, 2, 3)", 1, 1, "参数"},
    {"'abc\ndef'", 1, 1, "收尾"},                                                                      // 文字不许跨行
};
const ErrCase kEvalErr[] = {
    {"1 / 0", 1, 3, "除数为 0"}, {"5 % 0", 1, 3, "除数为 0"}, {"sqrt(-1)", 1, 1, "负数"}, {"10 ^ 400", 1, 4, "有限"}, {"1 + true", 1, 3, "数"},
    {"\"a\" + \"b\"", 1, 5, "数"}, {"!1", 1, 1, "真假"}, {"1 && true", 1, 3, "真假"}, {"1 == \"1\"", 1, 3, "同一种"}, {"\"a\" < \"b\"", 1, 5, "数"},
    {"{斑点.面积} > 5", 1, 1, "3 个值"}, {"{斑点.空} + 1", 1, 1, "缺值"}, {"{不存在.x}", 1, 1, "没有"}, {"{斑点.面积}[4]", 1, 8, "超出"}, {"{斑点.面积}[0]", 1, 8, "1 起"},
    {"{斑点.面积}[1.5]", 1, 8, "整数"}, {"5[1]", 1, 2, "只有引用"}, {"{字典.m} + 1", 1, 1, "不是数、真假或文字"}, {"regex('a', '(')", 1, 1, "正则"}, {"contains(1, 'a')", 1, 1, "文字"},
    {"avg({斑点.空})", 1, 1, "没有值"}, {"-true", 1, 1, "数"}, {"round(1.5, 11)", 1, 1, "位数"}, {"abs('x')", 1, 1, "数"}, {"sum('x')", 1, 1, "数"},
    {"{找圆.ok} > 1", 1, 9, "数"}, {"1 + 2\n + 3 / 0", 2, 6, "除数为 0"}, {"{斑点.面积} + {卡尺.宽度}", 1, 1, "3 个值"}, {"max({不存在.x}, 3)", 1, 5, "没有"},
    {"min({斑点.面积}) + 'a'", 1, 14, "数"}, {"max({读码.文字})", 1, 1, "只收数"},
};
}

TEST_CASE("P5a 表达式：数的运算——优先级、结合性、一元负号与乘方、函数、引用（节点名带点 / 空格）、下标、汇总") {
    for (const NumCase& c : kNum) {
        const std::string strExpr = c.szExpr;
        INFO("表达式: " << strExpr);
        Value v;
        Error e;
        const EvalStatus st = run(c.szExpr, &v, &e);
        REQUIRE_MESSAGE(st == EvalStatus::Ok, e.toString().toStdString());
        CHECK(v.kind == ValueKind::Number);
        CHECK(v.dNum == doctest::Approx(c.dWant));
    }
}

TEST_CASE("P5a 表达式：真假——比较、逻辑、短路（没求的一边里的错误与不适用都不算）、文字比较、contains / regex") {
    for (const BoolCase& c : kBool) {
        const std::string strExpr = c.szExpr;
        INFO("表达式: " << strExpr);
        Value v;
        Error e;
        const EvalStatus st = run(c.szExpr, &v, &e);
        REQUIRE_MESSAGE(st == EvalStatus::Ok, e.toString().toStdString());
        CHECK(v.kind == ValueKind::Bool);
        CHECK(v.bVal == c.bWant);
    }
}

TEST_CASE("P5a 表达式：文字——两种引号、转义、引用取文字、文字里的花括号不是引用") {
    for (const TextCase& c : kText) {
        const std::string strExpr = c.szExpr;
        INFO("表达式: " << strExpr);
        Value v;
        Error e;
        const EvalStatus st = run(c.szExpr, &v, &e);
        REQUIRE_MESSAGE(st == EvalStatus::Ok, e.toString().toStdString());
        CHECK(v.kind == ValueKind::Text);
        CHECK(v.strText == QString::fromUtf8(c.szWant));
    }
}

TEST_CASE("P5a 表达式：引用落在分支没走到的节点上——整条不适用") {
    for (const char* sz : kSkipped) {
        const std::string strExpr = sz;
        INFO("表达式: " << strExpr);
        Value v;
        Error e;
        CHECK(run(sz, &v, &e) == EvalStatus::Skipped);
    }
}

TEST_CASE("P5a 表达式：语法错——编译失败，指到第几行第几列并说清") {
    for (const ErrCase& c : kCompileErr) {
        const std::string strExpr = c.szExpr;
        INFO("表达式: " << strExpr);
        Error e;
        const ProgramPtr p = compile(QString::fromUtf8(c.szExpr), &e);
        INFO("报错: " << e.toString().toStdString());
        CHECK(p == nullptr);
        CHECK(e.nLine == c.nLine);
        CHECK(e.nCol == c.nCol);
        CHECK(e.strMessage.contains(QString::fromUtf8(c.szNeedle)));
    }
    Error e;
    REQUIRE(compile(QStringLiteral("1 +\n  * 2"), &e) == nullptr);
    CHECK(e.toString().contains(QStringLiteral("第 2 行第 3 列")));   // 给现场看的整句
}

TEST_CASE("P5a 表达式：求值错——编译过、求值时出错，指到出错的那个运算 / 引用 / 函数 / 下标并说清，不产出 NaN") {
    for (const ErrCase& c : kEvalErr) {
        const std::string strExpr = c.szExpr;
        INFO("表达式: " << strExpr);
        Error e;
        const ProgramPtr p = compile(QString::fromUtf8(c.szExpr), &e);
        REQUIRE_MESSAGE(p != nullptr, e.toString().toStdString());
        Value v;
        Error eEval;
        CHECK(p->evaluate(table().resolver(), &v, &eEval) == EvalStatus::Error);
        INFO("报错: " << eEval.toString().toStdString());
        CHECK(eEval.nLine == c.nLine);
        CHECK(eEval.nCol == c.nCol);
        CHECK(eEval.strMessage.contains(QString::fromUtf8(c.szNeedle)));
    }
}

TEST_CASE("P5a 表达式：引用抽取（带位置、键先拼好；文字里的花括号不算；语法错也照抽）与改名跟随（只动节点名）") {
    const QVector<Reference> refs = referencesIn(QStringLiteral("{A.x} + {卡尺.左.x} * 2"));
    REQUIRE(refs.size() == 2);
    CHECK(refs[0].strNode == QStringLiteral("A"));
    CHECK(refs[0].strField == QStringLiteral("x"));
    CHECK(refs[0].strKey == QStringLiteral("A.x"));
    CHECK(refs[0].nStart == 0);
    CHECK(refs[0].nLength == 5);
    CHECK(refs[1].strNode == QStringLiteral("卡尺.左"));
    CHECK(refs[1].strField == QStringLiteral("x"));
    CHECK(refs[1].nStart == 8);
    CHECK(refs[1].nLength == 8);
    const QVector<Reference> inStr = referencesIn(QStringLiteral("'{A.x}' + {B.y}"));
    REQUIRE(inStr.size() == 1);
    CHECK(inStr[0].strKey == QStringLiteral("B.y"));
    const QVector<Reference> broken = referencesIn(QStringLiteral("1 + + {C.z} ("));   // 语法错
    REQUIRE(broken.size() == 1);
    CHECK(broken[0].strKey == QStringLiteral("C.z"));
    Error e;
    const ProgramPtr p = compile(QStringLiteral("{卡尺.左.x} > {卡尺 2.x} && {卡尺.左.x} < 9"), &e);
    REQUIRE_MESSAGE(p != nullptr, e.toString().toStdString());
    REQUIRE(p->references().size() == 3);                                   // 出现几次记几次
    CHECK(p->references()[0].strKey == QStringLiteral("卡尺.左.x"));
    CHECK(p->references()[1].strKey == QStringLiteral("卡尺 2.x"));
    const auto fnRename = [](const QString& strNode) { return strNode == QStringLiteral("A") ? QStringLiteral("甲") : strNode; };
    CHECK(renameReferences(QStringLiteral("{A.x} + {A.y} + {B.x} + '{A.x}'"), fnRename) == QStringLiteral("{甲.x} + {甲.y} + {B.x} + '{A.x}'"));
    CHECK(renameReferences(QStringLiteral("{ A .x} > 1"), fnRename) == QStringLiteral("{甲.x} > 1"));   // 改了的那处按规范写法重写
    CHECK(renameReferences(QStringLiteral("{B.x} > 1"), fnRename) == QStringLiteral("{B.x} > 1"));     // 没改的一个字不动
    CHECK(renameReferences(QStringLiteral("{ B .x} + {A.y}"), fnRename) == QStringLiteral("{ B .x} + {甲.y}"));   // 没改的连空格写法都留着
    CHECK(renameReferences(QStringLiteral("abs({A.v}"), fnRename) == QStringLiteral("abs({甲.v}"));    // 语法错也照改
}

TEST_CASE("P5a 表达式：结果表的值转表达式的值——数值型、布尔、文字；别的类型拒绝并说是什么") {
    Value v;
    QString strErr;
    REQUIRE(valueFromVariant(QVariant(3), &v, &strErr));
    CHECK(v.kind == ValueKind::Number);
    CHECK(v.dNum == doctest::Approx(3.0));
    REQUIRE(valueFromVariant(QVariant(qulonglong(9)), &v, &strErr));
    CHECK(v.dNum == doctest::Approx(9.0));
    REQUIRE(valueFromVariant(QVariant(2.5f), &v, &strErr));
    CHECK(v.dNum == doctest::Approx(2.5));
    REQUIRE(valueFromVariant(QVariant(true), &v, &strErr));
    CHECK(v.kind == ValueKind::Bool);
    CHECK(v.bVal);
    REQUIRE(valueFromVariant(QVariant(QStringLiteral("OK")), &v, &strErr));
    CHECK(v.kind == ValueKind::Text);
    CHECK(v.strText == QStringLiteral("OK"));
    CHECK_FALSE(valueFromVariant(QVariant(QVariantMap{{QStringLiteral("a"), 1}}), &v, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(valueFromVariant(QVariant(), &v, &strErr));                 // 空 QVariant
}

TEST_CASE("P5a 表达式：性能——一条典型判定表达式编译一次、求值 1000 次（Release 验收 < 1 ms；Debug 只防算法退化）") {
    Error e;
    const ProgramPtr p = compile(QStringLiteral("abs({卡尺.左.x} - {卡尺 2.x}) < 1.5 && {找圆.ok} && max({斑点.面积}) <= 30"), &e);
    REQUIRE_MESSAGE(p != nullptr, e.toString().toStdString());
    const Resolver fn = table().resolver();
    Value v;
    Error eEval;
    REQUIRE(p->evaluate(fn, &v, &eEval) == EvalStatus::Ok);
    CHECK(v.kind == ValueKind::Bool);
    CHECK(v.bVal);
    QElapsedTimer t;
    t.start();
    for (int i = 0; i < 1000; ++i) p->evaluate(fn, &v, &eEval);
    const qint64 nUs = t.nsecsElapsed() / 1000;
    MESSAGE("1000 次求值 " << nUs << " µs");
#ifdef NDEBUG
    CHECK(nUs < 1000);    // 计划验收：1000 次 < 1 ms（裁定 P5-h：Release 下量）
#else
    CHECK(nUs < 50000);   // Debug：只防算法退化（MSVC Debug 慢一个数量级）
#endif
}

TEST_CASE("P5a 表达式：用例条数（计划验收「100 条表达式用例」）") {
    const size_t nTotal = std::size(kNum) + std::size(kBool) + std::size(kText) + std::size(kSkipped) + std::size(kCompileErr) + std::size(kEvalErr);
    MESSAGE("表达式用例 " << nTotal << " 条");
    CHECK(nTotal >= 100);
}

TEST_CASE("P5a 表达式：错误分类——语法错与类型不对 / 多值进标量 / 下标写法 / 正则 / 值类型算配置错；除以 0、负数开方、非有限、缺值、越界、空列表算数据问题") {
    Error eSyntax;
    REQUIRE(compile(QStringLiteral("1 +"), &eSyntax) == nullptr);
    CHECK(eSyntax.bConfig);
    const char* const kConfig[] = {"1 + true", "{斑点.面积} > 5", "5[1]", "{字典.m} + 1", "regex('a', '(')", "abs('x')", "round(1.5, 11)",
                                   "!1", "1 == \"1\"", "{斑点.面积}[0]", "max({读码.文字})", "1 && true", "-true", "contains(1, 'a')", "sum('x')"};
    const char* const kData[] = {"1 / 0", "5 % 0", "sqrt(-1)", "10 ^ 400", "{斑点.空} + 1", "{不存在.x}", "{斑点.面积}[4]", "avg({斑点.空})"};
    for (const char* sz : kConfig) {
        const std::string strExpr = sz;
        INFO("表达式: " << strExpr);
        Value v;
        Error e;
        REQUIRE(run(sz, &v, &e) == EvalStatus::Error);
        CHECK(e.bConfig);
    }
    for (const char* sz : kData) {
        const std::string strExpr = sz;
        INFO("表达式: " << strExpr);
        Value v;
        Error e;
        REQUIRE(run(sz, &v, &e) == EvalStatus::Error);
        CHECK_FALSE(e.bConfig);
    }
}

TEST_CASE("P5c 表达式：引用的用法——汇总函数的直接参数与下标的被取者算「列表处」（多值也行），别处是标量处") {
    Error e;
    const ProgramPtr p = compile(QStringLiteral("max({斑点.面积}) + {卡尺.宽度} + {斑点.面积}[2] + count(({斑点.面积})) + abs({卡尺.宽度}) + sum({斑点.面积} + 1)"), &e);
    REQUIRE_MESSAGE(p != nullptr, e.toString().toStdString());
    REQUIRE(p->references().size() == 6);
    CHECK(p->references()[0].bListOk);          // max 的直接参数
    CHECK_FALSE(p->references()[1].bListOk);    // 加法里：标量处
    CHECK(p->references()[2].bListOk);          // 下标的被取者
    CHECK(p->references()[3].bListOk);          // 括号不算隔了一层：count 的直接参数
    CHECK_FALSE(p->references()[4].bListOk);    // abs 不是汇总
    CHECK_FALSE(p->references()[5].bListOk);    // sum 的参数是个加法：引用在加法里，标量处
    CHECK_FALSE(referencesIn(QStringLiteral("max({斑点.面积})")).value(0).bListOk);   // 只抽引用不分析用法
}
