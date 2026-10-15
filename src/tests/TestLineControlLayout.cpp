// 20261015 ZJH Q13d-T5 产线控制块的结果区与迭代参数区（设计 docs/superpowers/specs/2026-10-15-quartz-q13d-single-job-results-design.md R8）：
// 各段偏移与跨度（按每类型预留个数）、结果编码逐字核（记录头、使用位、BOOL 按位、INT 负数、DINT / REAL 低字在前、STRING UTF-8 低字节在前补 0、
// 无效与超出预留的不写）、迭代参数解码（只收使用位为 1 的）、字符串往返与截断、超出预留的项点名
#include <doctest/doctest.h>
#include "LineControlLayout.h"   // 被测

using namespace quartz::vision;  // 20261015 ZJH 被测类型都在视觉内核命名空间里，用例里直接写短名

namespace {  // 20261015 ZJH 本文件私有的辅助函数

// 20261015 ZJH 一个有效的值
ExposedValue lcbVal(ExposeType eType, int nSlot, const QVariant& v, quint8 nFlags = exposeflag::kValid | exposeflag::kComputed) {
    ExposedValue out;      // 20261015 ZJH 要返回的开放值
    out.eType = eType;     // 20261015 ZJH 类型决定落在哪一段
    out.nSlot = nSlot;     // 20261015 ZJH 位号决定段内位置
    out.value = v;         // 20261015 ZJH 值本身
    out.nFlags = nFlags;   // 20261015 ZJH 标志：缺省有效 + 已计算；传 0 造无效值
    return out;            // 20261015 ZJH 返回拼好的值
}

// 20261015 ZJH 结果区：BOOL 17、INT 2、DINT 1、REAL 3、STRING 1；迭代参数区：DINT 2、REAL 1
LineControlLayout sampleLayout() {
    LineTypeCounts res;   // 20261015 ZJH 结果区每类型预留个数
    res.nBool = 17;       // 20261015 ZJH 17 个：使用位与值都要跨到第二个字
    res.nInt = 2;         // 20261015 ZJH INT 2 个
    res.nDInt = 1;        // 20261015 ZJH DINT 1 个
    res.nReal = 3;        // 20261015 ZJH REAL 3 个
    res.nString = 1;      // 20261015 ZJH STRING 1 个
    LineTypeCounts it;    // 20261015 ZJH 迭代参数区每类型预留个数
    it.nDInt = 2;         // 20261015 ZJH DINT 2 个
    it.nReal = 1;         // 20261015 ZJH REAL 1 个
    return LineControlLayout(res, it);   // 20261015 ZJH 返回按两区预留构造的布局
}

}   // namespace

// 20261015 ZJH 测各段字数、结果区各段偏移、迭代参数区起点与偏移、总跨度，以及全 0 布局的跨度
TEST_CASE("Q13d-T5 control layout: sections are packed by type in a fixed order after the record header") {
    const LineControlLayout lay = sampleLayout();   // 20261015 ZJH 样例布局
    // 20261015 ZJH 单段字数：使用位字 + 值字
    CHECK(LineControlLayout::sectionWords(ExposeType::Bool, 17) == 4);     // 20261015 ZJH 使用位 2 + 值 2
    CHECK(LineControlLayout::sectionWords(ExposeType::String, 1) == 17);   // 20261015 ZJH 使用位 1 + 16
    CHECK(LineControlLayout::sectionWords(ExposeType::Real, 0) == 0);      // 20261015 ZJH 没预留：不存在
    // 20261015 ZJH 结果区：记录头 8 字后按 BOOL→INT→DINT→REAL→STRING 依次排
    CHECK(lay.resultSectionOffset(ExposeType::Bool) == 8);
    CHECK(lay.resultSectionOffset(ExposeType::Int) == 12);
    CHECK(lay.resultSectionOffset(ExposeType::DInt) == 15);
    CHECK(lay.resultSectionOffset(ExposeType::Real) == 18);
    CHECK(lay.resultSectionOffset(ExposeType::String) == 25);
    CHECK(lay.resultSpan() == 42);
    CHECK(lay.iterBase() == 72);                                           // 20261015 ZJH 30 + 42
    // 20261015 ZJH 迭代参数区：DINT 段（使用位 1 + 值 4）在前，REAL 段随后；总跨度 = 72 + 8
    CHECK(lay.iterSectionOffset(ExposeType::DInt) == 0);
    CHECK(lay.iterSectionOffset(ExposeType::Real) == 5);
    CHECK(lay.iterSpan() == 8);
    CHECK(lay.span() == 80);
    const LineControlLayout empty;   // 20261015 ZJH 全 0：只有记录头
    // 20261015 ZJH 空布局：结果区只剩记录头、没有迭代参数区、总跨度 30 + 8
    CHECK(empty.resultSpan() == 8);
    CHECK(empty.iterSpan() == 0);
    CHECK(empty.span() == 38);
}

// 20261015 ZJH 测结果编码逐字：记录头、各类型使用位与值、负数补码、低字在前、UTF-8 字节序；无效值与超出预留的位号不写
TEST_CASE("Q13d-T5 control layout: a result is encoded word by word; invalid values and slots beyond the reservation stay zero") {
    const LineControlLayout lay = sampleLayout();   // 20261015 ZJH 样例布局（结果区 42 字）
    LineResultRecord rec;                     // 20261015 ZJH 待编码的一条结果
    rec.nResultId = 0x00012345;               // 20261015 ZJH 结果号跨两个字，核低字在前
    rec.nJobId = 7;                           // 20261015 ZJH 作业号
    rec.nRecipeNo = -1;                       // 20261015 ZJH 配方号取负数，核补码
    rec.eState = LineResultState::Completed;  // 20261015 ZJH 结果状态：已完成
    rec.nJudge = linejudge::kNg;              // 20261015 ZJH 判定：NG
    // 20261015 ZJH 各类型各放一个有效值，外加一个无效值与一个超出预留的值
    rec.vecValues = {lcbVal(ExposeType::Bool, 16, true), lcbVal(ExposeType::Bool, 1, false), lcbVal(ExposeType::Int, 1, -5),
                     lcbVal(ExposeType::DInt, 0, -70000), lcbVal(ExposeType::Real, 2, 1.5f), lcbVal(ExposeType::String, 0, QStringLiteral("测A")),  // 20261015 ZJH 中文 + ASCII 核 UTF-8 字节序
                     lcbVal(ExposeType::Real, 0, 9.0f, 0),            // 20261015 ZJH 无效：不写
                     lcbVal(ExposeType::Real, 3, 9.0f)};               // 20261015 ZJH 位号 3 超出预留（3 个）：不写
    const QVector<quint16> w = lay.encodeResult(rec);   // 20261015 ZJH 调被测的编码
    REQUIRE(w.size() == 42);   // 20261015 ZJH 字数 = 结果区跨度
    // 20261015 ZJH 记录头：结果号低字在前、作业号
    CHECK(w[0] == 0x2345);
    CHECK(w[1] == 0x0001);
    CHECK(w[2] == 7);
    CHECK(w[4] == 0xFFFF);   // 20261015 ZJH 配方号 -1
    CHECK(w[5] == 0xFFFF);   // 20261015 ZJH 配方号高字也是全 1
    CHECK(w[6] == 1);        // 20261015 ZJH 已完成
    CHECK(w[7] == 2);        // 20261015 ZJH NG
    CHECK(w[8] == 0x0002);   // 20261015 ZJH BOOL 使用位：位号 1
    CHECK(w[9] == 0x0001);   // 20261015 ZJH 位号 16 在第二个使用位字
    CHECK(w[10] == 0x0000);  // 20261015 ZJH BOOL 值：位号 1 是假
    CHECK(w[11] == 0x0001);  // 20261015 ZJH 位号 16 是真
    CHECK(w[12] == 0x0002);  // 20261015 ZJH INT 使用位：位号 1
    CHECK(w[13] == 0);       // 20261015 ZJH INT 位号 0 没给值：0
    CHECK(w[14] == 0xFFFB);  // 20261015 ZJH -5
    CHECK(w[15] == 0x0001);  // 20261015 ZJH DINT 使用位
    CHECK(w[16] == 0xEE90);  // 20261015 ZJH -70000 = 0xFFFEEE90，低字在前
    CHECK(w[17] == 0xFFFE);  // 20261015 ZJH -70000 的高字
    CHECK(w[18] == 0x0004);  // 20261015 ZJH REAL 使用位：只有位号 2（0 无效、3 超出）
    CHECK(w[19] == 0);       // 20261015 ZJH 位号 0 的值没写
    CHECK(w[20] == 0);       // 20261015 ZJH 位号 0 值的高字也没写
    CHECK(w[23] == 0x0000);  // 20261015 ZJH 1.5f = 0x3FC00000，低字在前
    CHECK(w[24] == 0x3FC0);  // 20261015 ZJH 1.5f 的高字
    CHECK(w[25] == 0x0001);  // 20261015 ZJH STRING 使用位
    CHECK(w[26] == 0xB5E6);  // 20261015 ZJH 「测」= E6 B5 8B，第一个字节在低 8 位
    CHECK(w[27] == 0x418B);  // 20261015 ZJH 8B、'A'
    CHECK(w[28] == 0);       // 20261015 ZJH 补 0
}

// 20261015 ZJH 测迭代参数解码：只收使用位为 1 的项；DINT 负数与 REAL 低字在前；输入为空时不越界
TEST_CASE("Q13d-T5 control layout: iteration words decode only items whose use bit is set") {
    const LineControlLayout lay = sampleLayout();   // 20261015 ZJH 样例布局（迭代参数区 8 字）
    QVector<quint16> w(lay.iterSpan(), 0);          // 20261015 ZJH 模拟 PLC 写进迭代参数区的字，先全 0
    w[0] = 0x0002;   // 20261015 ZJH DINT 使用位：位号 1（位号 0 写了值但没置位）
    w[1] = 99;       // 20261015 ZJH DINT 位号 0 的值（不收）
    w[3] = 0xFFFD;   // 20261015 ZJH DINT 位号 1 = -3
    w[4] = 0xFFFF;   // 20261015 ZJH -3 的高字
    w[5] = 0x0001;   // 20261015 ZJH REAL 使用位：位号 0
    w[6] = 0x0000;   // 20261015 ZJH 2.5f = 0x40200000
    w[7] = 0x4020;   // 20261015 ZJH 2.5f 的高字
    const QVector<LineIterParam> vec = lay.decodeIter(w);   // 20261015 ZJH 调被测的解码
    REQUIRE(vec.size() == 2);   // 20261015 ZJH 只有 DINT#1 与 REAL#0 两项（DINT#0 没置使用位）
    // 20261015 ZJH 按类型、位号顺序：先 DINT#1 = -3，再 REAL = 2.5
    CHECK(vec[0].eType == ExposeType::DInt);
    CHECK(vec[0].nSlot == 1);
    CHECK(vec[0].value.toInt() == -3);
    CHECK(vec[1].eType == ExposeType::Real);
    CHECK(vec[1].value.toFloat() == 2.5f);
    CHECK(lay.decodeIter({}).isEmpty());   // 20261015 ZJH 少了按 0 补：不越界、没有使用位
}

// 20261015 ZJH Q13d 评审 B-I4（变异 L-1…L-3）：BOOL 按位（跨到第二个字）、INT 有符号、STRING 按位号偏移；A-M9：坏 UTF-8 的文字值无效
TEST_CASE("Q13d review control layout: iteration BOOL, negative INT and STRING decode at their slots; broken UTF-8 decodes as invalid") {
    LineTypeCounts it;   // 20261015 ZJH 迭代参数区每类型预留个数
    it.nBool = 17;     // 20261015 ZJH 两个使用位字、两个值字
    it.nInt = 2;       // 20261015 ZJH INT 2 个
    it.nString = 3;    // 20261015 ZJH STRING 3 个
    const LineControlLayout lay(LineTypeCounts{}, it);   // 20261015 ZJH 结果区不预留，只有迭代参数区
    QVector<quint16> w(lay.iterSpan(), 0);               // 20261015 ZJH 模拟 PLC 写的迭代参数区，先全 0
    const int nBool = lay.iterSectionOffset(ExposeType::Bool);       // 20261015 ZJH BOOL 段首
    const int nBoolVal = nBool + LineControlLayout::useWords(17);    // 20261015 ZJH BOOL 值从这里起
    w[nBool + 1] = 0x0001;      // 20261015 ZJH 使用位：位号 16（第二个使用位字的第 0 位）
    w[nBoolVal + 1] = 0x0001;   // 20261015 ZJH 位号 16 的值 = 真（第二个值字）
    const int nInt = lay.iterSectionOffset(ExposeType::Int);   // 20261015 ZJH INT 段首
    w[nInt] = 0x0002;                                       // 20261015 ZJH 使用位：位号 1
    w[nInt + LineControlLayout::useWords(2) + 1] = 0xFFFE;  // 20261015 ZJH 位号 1 = -2
    const int nStr = lay.iterSectionOffset(ExposeType::String);   // 20261015 ZJH STRING 段首
    const int nStrVal = nStr + LineControlLayout::useWords(3);    // 20261015 ZJH STRING 值从这里起（每个位号 16 字）
    w[nStr] = 0x0006;   // 20261015 ZJH 使用位：位号 1、2
    const QVector<quint16> wOk = lcbStringWords(QStringLiteral("料号A"));   // 20261015 ZJH 合法字符串编成 16 个字
    for (int i = 0; i < 16; ++i) w[nStrVal + 16 + i] = wOk[i];   // 20261015 ZJH 位号 1：合法 UTF-8
    w[nStrVal + 32] = 0x00E6;   // 20261015 ZJH 位号 2：0xE6 是三字节汉字的头一个字节，后面直接 0 结尾——截在汉字中间
    const QVector<LineIterParam> vec = lay.decodeIter(w);   // 20261015 ZJH 调被测的解码
    REQUIRE(vec.size() == 4);   // 20261015 ZJH BOOL#16、INT#1、STRING#1、STRING#2 共 4 项
    // 20261015 ZJH BOOL 跨到第二个字的位号 16 = 真
    CHECK(vec[0].eType == ExposeType::Bool);
    CHECK(vec[0].nSlot == 16);
    CHECK(vec[0].value.toBool());
    // 20261015 ZJH INT 位号 1 按有符号解
    CHECK(vec[1].eType == ExposeType::Int);
    CHECK(vec[1].nSlot == 1);
    CHECK(vec[1].value.toInt() == -2);   // 20261015 ZJH 不是 65534
    // 20261015 ZJH STRING 位号 1 按位号偏移取到合法字符串
    CHECK(vec[2].eType == ExposeType::String);
    CHECK(vec[2].nSlot == 1);
    CHECK(vec[2].value.toString() == QStringLiteral("料号A"));
    // 20261015 ZJH STRING 位号 2 坏 UTF-8 仍列出，但值无效
    CHECK(vec[3].nSlot == 2);
    CHECK_FALSE(vec[3].value.isValid());   // 20261015 ZJH 坏 UTF-8：值无效（lineSetIterParams 整组拒）
    // 20261015 ZJH Q13d 变异 L02：位号 0 用了使用位、值字的第 0 位是 0——解出来是假（读错成使用位字会变成真）
    QVector<quint16> w2(lay.iterSpan(), 0);   // 20261015 ZJH 另一块迭代参数区
    w2[nBool] = 0x0001;                       // 20261015 ZJH 使用位：位号 0
    const QVector<LineIterParam> vec2 = lay.decodeIter(w2);   // 20261015 ZJH 解码
    REQUIRE(vec2.size() == 1);
    CHECK(vec2[0].eType == ExposeType::Bool);
    CHECK(vec2[0].nSlot == 0);
    CHECK_FALSE(vec2[0].value.toBool());
}

// 20261015 ZJH 测字符串编码 / 解码：固定 16 字、字节序、往返一致、超长截断、空串
TEST_CASE("Q13d-T5 control layout: strings round-trip through 16 words and stop at the first zero byte") {
    const QVector<quint16> w = lcbStringWords(QStringLiteral("abc"));   // 20261015 ZJH 短 ASCII 串编码
    REQUIRE(w.size() == 16);   // 20261015 ZJH 不论长短都是 16 字
    CHECK(w[0] == 0x6261);   // 20261015 ZJH 'a' 低 8 位、'b' 高 8 位
    CHECK(w[1] == 0x0063);   // 20261015 ZJH 'c' 在低 8 位，高 8 位是结尾的 0
    CHECK(lcbStringFromWords(w, 0) == QStringLiteral("abc"));   // 20261015 ZJH 解回原串
    CHECK(lcbStringFromWords(lcbStringWords(QString(40, QLatin1Char('x'))), 0) == QString(32, QLatin1Char('x')));   // 20261015 ZJH 截到 32 字节
    CHECK(lcbStringFromWords(lcbStringWords(QString()), 0).isEmpty());   // 20261015 ZJH 空串往返仍是空
}

// 20261015 ZJH 测超出预留的开放项点名：按结果区与迭代参数区各自的预留核
TEST_CASE("Q13d-T5 control layout: items beyond the reservation are named") {
    const LineControlLayout lay = sampleLayout();   // 20261015 ZJH 样例布局
    ExposeItem a;                          // 20261015 ZJH 超出预留的开放项
    a.strName = QStringLiteral("越界");    // 20261015 ZJH 名字，点名时打头
    a.eType = ExposeType::DInt;            // 20261015 ZJH DINT 类型
    a.nSlot = 4;   // 20261015 ZJH 结果区 DINT 只预留 1 个
    ExposeItem b;                          // 20261015 ZJH 在预留之内的开放项
    b.strName = QStringLiteral("在内");    // 20261015 ZJH 名字
    b.eType = ExposeType::Real;            // 20261015 ZJH REAL 类型
    b.nSlot = 2;                           // 20261015 ZJH 结果区 REAL 预留 3 个，位号 2 在内
    const QStringList lst = lay.overReserved({a, b}, true);   // 20261015 ZJH 按结果区预留核
    REQUIRE(lst.size() == 1);   // 20261015 ZJH 只点名越界那一项
    CHECK(lst[0].startsWith(QStringLiteral("越界")));
    CHECK(lay.overReserved({a}, false).size() == 1);   // 20261015 ZJH 迭代参数区 DINT 预留 2 个：位号 4 也超
}
