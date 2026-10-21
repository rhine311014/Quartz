// 20261021 ZJH HC13-P5（设计 docs/superpowers/specs/2026-10-21-quartz-hc13-audit-hardening-design.md R5-1）：CSV 防公式注入。
// 节点名 / 检查项名 / 配方名都是现场可改的文字，「=HYPERLINK(…)」「@SUM(…)」带进导出文件，用 Excel / WPS 打开就会执行；
// 负数测量值（-0.05、-1e-3）照常是数字——这一条最容易被「一律加 '」的写法打坏
#include <doctest/doctest.h>

#include "PrecisionCheck.h"
#include "RecordExport.h"
#include "SaveResultsCsv.h"

#include <QString>
#include <string>

using quartz::app::csvField;

TEST_CASE("HC13-csv-formula-guard: record export neutralises formula-looking cells but keeps numbers numeric") {
    CHECK(csvField(QStringLiteral("=HYPERLINK(\"http://x\")")) == QStringLiteral("\"'=HYPERLINK(\"\"http://x\"\")\""));   // 20261021 ZJH 公式：加 ' 并加引号
    CHECK(csvField(QStringLiteral("@SUM(A1)")) == QStringLiteral("\"'@SUM(A1)\""));
    CHECK(csvField(QStringLiteral("+cmd")) == QStringLiteral("\"'+cmd\""));
    CHECK(csvField(QStringLiteral("-1+2")) == QStringLiteral("\"'-1+2\""));       // 20261021 ZJH 看着像数字开头，其实是算式
    CHECK(csvField(QStringLiteral("-")) == QStringLiteral("\"'-\""));             // 20261021 ZJH 单个符号不是数字
    CHECK(csvField(QStringLiteral("\tx")).startsWith(QStringLiteral("\"'")));     // 20261021 ZJH 制表符开头
    CHECK(csvField(QStringLiteral("-0.05")) == QStringLiteral("-0.05"));          // 20261021 ZJH 负数：原样
    CHECK(csvField(QStringLiteral("+12")) == QStringLiteral("+12"));
    CHECK(csvField(QStringLiteral("-1e-3")) == QStringLiteral("-1e-3"));
    CHECK(csvField(QStringLiteral("-.5")) == QStringLiteral("-.5"));
    CHECK(csvField(QStringLiteral("abc")) == QStringLiteral("abc"));              // 20261021 ZJH 普通文字：原样（原有口径不变）
    CHECK(csvField(QStringLiteral("a,b")) == QStringLiteral("\"a,b\""));
}

// 20261021 ZJH 评审 B-m7：精度体检报告的 CSV（对象名、说明、测量人是现场文字）同一口径
TEST_CASE("HC13-csv-formula-guard: the precision check report uses the same rule") {
    quartz::vision::precision::PrecisionSession s;            // 20261021 ZJH 一次体检
    quartz::vision::precision::PrecisionResult r;             // 20261021 ZJH 一条结果
    r.strTarget = QStringLiteral("=HYPERLINK(1)");
    r.strDetail = QStringLiteral("-0.05");
    r.strOperator = QStringLiteral("@op");
    s.vecResults << r;
    const QString strCsv = quartz::vision::precision::precisionReportCsv(s);
    CHECK(strCsv.contains(QStringLiteral("\"'=HYPERLINK(1)\"")));
    CHECK(strCsv.contains(QStringLiteral(",-0.05,")));   // 20261021 ZJH 负数照常
    CHECK(strCsv.contains(QStringLiteral("\"'@op\"")));
}

TEST_CASE("HC13-csv-formula-guard: the save-results plugin uses the same rule") {
    namespace sr = quartz::saveresults;
    CHECK(sr::field("=1+1") == std::string("\"'=1+1\""));
    CHECK(sr::field("@cmd") == std::string("\"'@cmd\""));
    CHECK(sr::field("-0.05") == std::string("\"-0.05\""));   // 20261021 ZJH 插件一律加引号；负数不加 '
    CHECK(sr::field("-1e-3") == std::string("\"-1e-3\""));
    CHECK(sr::field("-x") == std::string("\"'-x\""));
    CHECK(sr::field("plain") == std::string("\"plain\""));
    CHECK_FALSE(sr::looksLikeFormula(""));
    CHECK(sr::looksLikeFormula("+"));
    CHECK_FALSE(sr::looksLikeFormula("+3.5E+2"));
}
