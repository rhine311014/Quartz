// 20261012 ZJH Q9a-T2 机械手通用 TCP 文本协议的编解码（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.4、裁定 Q9a-R3）：
// MOVE 模板格式化（定点小数、−0 写成 0、恒定 Z / Rx / Ry）、关键字行首匹配（不分大小写、OK 不认成 OKAY）、POS 解析（字段顺序、_ 跳过、个数与非数报错）、
// 协议设置校验点名。用例名一律 ASCII 前缀（过滤用 -sf=*TestAsmRobotProtocol*）
#include <doctest/doctest.h>
#include "AsmRobotProtocol.h"   // 被测

#include <limits>
#include <string>

using namespace quartz::assembly;
namespace qal = quartz::align;

namespace {

// 20261012 ZJH 三根实轴 X / Y / Rz
qal::AxisVec axes3(double dX, double dY, double dRz) {
    qal::AxisVec v;               // 20261012 ZJH 实轴
    v.nCount = 3;
    v.arrV = {dX, dY, dRz, 0.0};
    return v;                     // 20261012 ZJH 交回
}

// 20261012 ZJH 校验并取原因（合法返回空串）
QString why(const AsmRobotMotionDef& d) {
    QString strErr;   // 20261012 ZJH 原因
    return d.validate(&strErr) ? QString() : strErr;
}

}   // namespace

TEST_CASE("Q9a-T2 robot protocol: MOVE formats controller X / Y / Rz and the constant Z / Rx / Ry with fixed decimals; minus zero is written as zero; a custom template and decimals are honoured") {
    AsmRobotMotionDef d;   // 20261012 ZJH 缺省口径
    CHECK(why(d).isEmpty());
    CHECK(asmRobotFormatMove(d, axes3(123.4567, -20.0, -1.5)) == QByteArray("MOVE 123.457,-20.000,0.000,180.000,0.000,-1.500"));
    CHECK(asmRobotFormatMove(d, axes3(-0.0004, 0.0, -0.0)) == QByteArray("MOVE 0.000,0.000,0.000,180.000,0.000,0.000"));   // 20261012 ZJH −0 写成 0
    AsmRobotMotionDef c = d;   // 20261012 ZJH 自定义：SCARA 只要 X Y Z Rz、一位小数
    c.strMove = QStringLiteral("P {x} {y} {z} {rz}");
    c.dZ = 35.0;
    c.nDecimals = 1;
    CHECK(why(c).isEmpty());
    CHECK(asmRobotFormatMove(c, axes3(123.4567, -20.0, -1.55)) == QByteArray("P 123.5 -20.0 35.0 -1.6"));
    CHECK(asmRobotNumber(2.0, 0) == QStringLiteral("2"));
    CHECK(asmRobotNumber(-0.4, 0) == QStringLiteral("0"));
}

TEST_CASE("Q9a-T2 robot protocol: keywords match at the start of the line, case-insensitive, on a word boundary; the rest is trimmed of separators") {
    QString strRest;   // 20261012 ZJH 关键字之后
    CHECK(asmRobotLineIs(QStringLiteral("OK"), "OK"));
    CHECK(asmRobotLineIs(QStringLiteral("OK"), "ok 12"));
    CHECK(asmRobotLineIs(QStringLiteral("OK"), "  OK,"));
    CHECK_FALSE(asmRobotLineIs(QStringLiteral("OK"), "OKAY"));
    CHECK_FALSE(asmRobotLineIs(QStringLiteral("POS"), "POSE 1,2,3"));
    CHECK_FALSE(asmRobotLineIs(QStringLiteral("OK"), "NOK"));
    CHECK_FALSE(asmRobotLineIs(QString(), "OK"));   // 20261012 ZJH 空关键字什么都不认
    REQUIRE(asmRobotLineIs(QStringLiteral("ERR"), "ERR: out of reach ;", &strRest));
    CHECK(strRest == QStringLiteral("out of reach"));
    REQUIRE(asmRobotLineIs(QStringLiteral("DONE"), "done", &strRest));
    CHECK(strRest.isEmpty());
}

TEST_CASE("Q9a-T2 robot protocol: POS is parsed by the field order (x / y / rz picked, _ skipped); wrong prefix, wrong count and non-numbers are named with the original line") {
    AsmRobotMotionDef d;   // 20261012 ZJH 缺省 x,y,z,rx,ry,rz
    qal::AxisVec v;
    QString strErr;
    REQUIRE(asmRobotParsePos(d, "POS 1.5,-2,0,180,0,30.25", &v, &strErr));
    CHECK(v.nCount == 3);
    CHECK(v.arrV[0] == 1.5);
    CHECK(v.arrV[1] == -2.0);
    CHECK(v.arrV[2] == 30.25);
    AsmRobotMotionDef s = d;   // 20261012 ZJH SCARA：只回 x y rz，空格分隔
    s.strPosFields = QStringLiteral("x, y, rz");
    REQUIRE(asmRobotParsePos(s, "pos 1 2 3", &v, &strErr));
    CHECK(v.arrV[2] == 3.0);
    AsmRobotMotionDef u = d;   // 20261012 ZJH 中间夹着不要的数
    u.strPosFields = QStringLiteral("x,_,y,_,rz");
    REQUIRE(asmRobotParsePos(u, "POS 1;9;2;9;3", &v, &strErr));
    CHECK(v.arrV[0] == 1.0);
    CHECK(v.arrV[1] == 2.0);
    CHECK(v.arrV[2] == 3.0);
    AsmRobotMotionDef w = d;   // 20261012 ZJH 字段换序（x 不在第一个）：按字段名取，不按位置
    w.strPosFields = QStringLiteral("rz,y,x");
    REQUIRE(asmRobotParsePos(w, "POS 30,2,1", &v, &strErr));
    CHECK(v.arrV[0] == 1.0);
    CHECK(v.arrV[1] == 2.0);
    CHECK(v.arrV[2] == 30.0);
    CHECK_FALSE(asmRobotParsePos(d, "POSE 1,2,3,4,5,6", &v, &strErr));
    CHECK(strErr.contains(QStringLiteral("POSE")));
    CHECK_FALSE(asmRobotParsePos(d, "POS 1,2,3", &v, &strErr));
    CHECK(strErr.contains(QStringLiteral("3 个")));
    CHECK(strErr.contains(QStringLiteral("6 个")));
    CHECK_FALSE(asmRobotParsePos(d, "POS 1,2,x,4,5,6", &v, &strErr));
    CHECK(strErr.contains(QStringLiteral("第 3 个")));
}

TEST_CASE("Q9a-T2 robot protocol: settings validation names the problem (placeholders, keywords, POS fields, ranges); DONE may be empty only when polling") {
    AsmRobotMotionDef d;   // 20261012 ZJH 缺省合法
    AsmRobotMotionDef e = d;
    e.strMove = QStringLiteral("MOVE {x},{y},{a},{rz}");
    CHECK(why(e).contains(QStringLiteral("{a}")));
    e = d;
    e.strMove = QStringLiteral("MOVE {x},{y}");
    CHECK(why(e).contains(QStringLiteral("{rz}")));
    e = d;
    e.strAck = QStringLiteral("  ");
    CHECK(why(e).contains(QStringLiteral("接了")));
    e = d;
    e.strDone.clear();
    CHECK(why(e).contains(QStringLiteral("到位")));
    e.bWaitDone = false;   // 20261012 ZJH 轮询到位时不要 DONE
    CHECK(why(e).isEmpty());
    e = d;
    e.strPosFields = QStringLiteral("x,y,w,rz");
    CHECK(why(e).contains(QStringLiteral("「w」")));
    e = d;
    e.strPosFields = QStringLiteral("x,x,y,rz");
    CHECK(why(e).contains(QStringLiteral("不止一次")));
    e = d;
    e.strPosFields = QStringLiteral("x,y,z");
    CHECK(why(e).contains(QStringLiteral("「rz」")));
    e = d;
    e.nDecimals = 7;
    CHECK(why(e).contains(QStringLiteral("小数位")));
    e = d;
    e.dInPosMm = 0.0;
    CHECK(why(e).contains(QStringLiteral("到位门限")));
    e = d;
    e.nAckTimeoutMs = 3000;
    CHECK(why(e).contains(QStringLiteral("2000")));
    e = d;
    e.nPollMs = 5;
    CHECK(why(e).contains(QStringLiteral("轮询")));
    e = d;
    e.dRx = std::numeric_limits<double>::quiet_NaN();
    CHECK(why(e).contains(QStringLiteral("有限数")));
}

// 20261012 ZJH Q9a-T4 机器人请求的设置校验
TEST_CASE("Q9a-T4 robot request settings: defaults are valid; empty keyword or templates, unknown placeholders (pose ones in the NG template) and bad decimals are named") {
    AsmRobotReqDef d;
    QString strErr;
    CHECK(d.validate(&strErr));
    AsmRobotReqDef e = d;
    e.strRequest = QStringLiteral(" ");
    CHECK_FALSE(e.validate(&strErr));
    CHECK(strErr.contains(QStringLiteral("关键字")));
    e = d;
    e.strOk.clear();
    CHECK_FALSE(e.validate(&strErr));
    CHECK(strErr.contains(QStringLiteral("成功回复")));
    e = d;
    e.strOk = QStringLiteral("OK {cmd} {foo}");
    CHECK_FALSE(e.validate(&strErr));
    CHECK(strErr.contains(QStringLiteral("{foo}")));
    e = d;
    e.strNg = QStringLiteral("NG {cmd} {x}");   // 20261012 ZJH NG 回复里没有位姿
    CHECK_FALSE(e.validate(&strErr));
    CHECK(strErr.contains(QStringLiteral("NG 回复")));
    CHECK(strErr.contains(QStringLiteral("{x}")));
    e = d;
    e.strOk = QStringLiteral("OK {cmd} {part} {x} {y} {rz} {dx} {dy} {dd} {loops}");   // 20261012 ZJH 全部占位都认得
    e.strNg = QStringLiteral("NG {cmd} {err} {part}");
    CHECK(e.validate(&strErr));
    e.nDecimals = 7;
    CHECK_FALSE(e.validate(&strErr));
    CHECK(strErr.contains(QStringLiteral("7")));
}

// 20261012 ZJH Q9a 整分支评审修正（第 1 批）：模板与关键字要一行字（A-M4）；按小数位取整的目标（A-I5）
TEST_CASE("Q9a review A-M4 robot protocol: templates and keywords must be one line - CR, LF or NUL in any of them is refused, naming which") {
    AsmRobotMotionDef d;
    d.strMove = QStringLiteral("MOVE {x},{y}\n{rz}");
    CHECK(why(d).contains(QStringLiteral("MOVE 模板")));
    CHECK(why(d).contains(QStringLiteral("一行")));
    d = AsmRobotMotionDef{};
    d.strAck = QStringLiteral("OK\r");
    CHECK(why(d).contains(QStringLiteral("接了")));
    d = AsmRobotMotionDef{};
    d.strGetPos = QStringLiteral("GET") + QChar(0) + QStringLiteral("POS");
    CHECK(why(d).contains(QStringLiteral("读位姿命令")));
    d = AsmRobotMotionDef{};
    d.strPosFields = QStringLiteral("x,y,\nrz");
    CHECK(why(d).contains(QStringLiteral("位姿字段")));
    AsmRobotReqDef r;
    QString strErr;   // 20261012 ZJH 原因
    r.strOk = QStringLiteral("OK {cmd}\r\n{x}");
    CHECK_FALSE(r.validate(&strErr));
    CHECK(strErr.contains(QStringLiteral("成功回复")));
    CHECK(strErr.contains(QStringLiteral("一行")));
    r = AsmRobotReqDef{};
    r.strRequest = QStringLiteral("REQ\n");
    CHECK_FALSE(r.validate(&strErr));
    CHECK(strErr.contains(QStringLiteral("关键字")));
    CHECK(asmRobotTextIsOneLine(QStringLiteral("MOVE {x},{y},{rz}")));
    CHECK_FALSE(asmRobotTextIsOneLine(QStringLiteral("A\rB")));
}

TEST_CASE("Q9a review A-I5 robot protocol: the rounded target is exactly what MOVE writes - X / Y / Rz rounded to the decimals, the count kept") {
    AsmRobotMotionDef d;
    d.nDecimals = 1;
    const qal::AxisVec v = asmRobotRoundedAxes(d, axes3(123.4567, -45.6789, 12.345));
    CHECK(v.nCount == 3);
    CHECK(v.arrV[0] == 123.5);
    CHECK(v.arrV[1] == -45.7);
    CHECK(v.arrV[2] == 12.3);
    d.nDecimals = 0;
    CHECK(asmRobotRoundedAxes(d, axes3(0.4, -0.4, 2.6)).arrV[2] == 3.0);
    CHECK(asmRobotRoundedAxes(d, axes3(0.4, -0.4, 2.6)).arrV[1] == 0.0);   // 20261012 ZJH −0 写成 0
}
