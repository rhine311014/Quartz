// 20261005 ZJH BetterVision 对位复刻 P1-6a：对位界面的纯函数用例——字段表、JSON 路径读写、标定页的行、运行页 / 对位面板的状态行。
//
// 压舱的几条：
//   ① 字段表里每个路径都对得上 P1-3 写出的 JSON（写错一个字母，那个编辑器就永远显示 0、改了也写不进去）；
//      枚举字段的结构缺省值在下拉项里、数值字段的缺省值在范围里（否则编辑器一建好就把值钳歪）；
//   ② JSON 路径写失败时原对象一个字不动；数组不自动加长（25 组补偿表加长就是坏数据）；
//   ③ 标定页：没标定只说「未标定」不显示缺省单位阵；NaN 一律显示「—」并判 NG；文件里存的评价优先；
//   ④ 状态行：偏差 4 位小数、耗时 1 位小数、正在连是琥珀不是红、没回复结果码说「不回复」。
#include <doctest/doctest.h>
#include "AlignCalib.h"         // quartz::align::CalibEvaluation：存下的评价
#include "AlignCalibRecord.h"   // quartz::align::AlignCalibRecord：标定记录
#include "AlignCalibRows.h"     // 被测：标定页的行
#include "AlignConfig.h"        // quartz::align::AlignConfig：结构缺省的 JSON
#include "AlignFieldSpec.h"     // 被测：字段表与 JSON 路径
#include "AlignProduct.h"       // quartz::align::AlignProductTable：品种缺省的 JSON
#include "AlignStatusRows.h"    // 被测：状态行

#include <QJsonArray>           // 构造 JSON
#include <cmath>                // std::cos / std::sin
#include <limits>               // quiet_NaN / infinity
#include <string>               // INFO 打印 QString

using namespace quartz::ui;
namespace qa = quartz::align;

namespace {

// 20261005 ZJH 结构缺省的 align 段（一个工位 WS0，一个位置映射）
QJsonObject defaultAlign() {
    qa::AlignWorkstationConfig ws;               // 20261005 ZJH 结构缺省工位
    ws.strName = QStringLiteral("WS0");
    qa::AlignPositionConfig pos;                 // 20261005 ZJH 一个位置映射
    pos.nIndex = 0;
    ws.vecPositions.push_back(pos);
    qa::AlignConfig cfg;                         // 20261005 ZJH 段
    cfg.vecWorkstations.push_back(ws);
    return cfg.toJson();                         // 20261005 ZJH 返回写出
}

// 20261005 ZJH 结构缺省的一个品种 JSON（位置数 2）
QJsonObject defaultProduct() {
    qa::AlignProductTable t;                     // 20261005 ZJH 空表
    t.ensureCount(1, 2);                         // 20261005 ZJH 补一个缺省品种
    return t.toJson().value(QStringLiteral("products")).toArray().at(0).toObject();   // 20261005 ZJH 返回第一个品种
}

// 20261005 ZJH 字段表的一致性检查：路径对得上、枚举缺省在项里、数值缺省在范围里
void checkSpecs(const QVector<AlignFieldSpec>& vecSpecs, const QJsonObject& jo, const char* szWhat) {
    REQUIRE_FALSE(vecSpecs.isEmpty());
    for (const AlignFieldSpec& s : vecSpecs) {   // 20261005 ZJH 逐个字段
        const QJsonValue v = alignJsonGet(jo, s.strPath);   // 20261005 ZJH 按路径取缺省值
        INFO(szWhat, " path=", s.strPath.toStdString(), " label=", s.strLabel.toStdString());
        CHECK_FALSE(v.isUndefined());            // 20261005 ZJH 路径对得上
        CHECK_FALSE(s.strLabel.isEmpty());       // 20261005 ZJH 有显示名
        CHECK_FALSE(s.strGroup.isEmpty());       // 20261005 ZJH 有分组
        if (s.eKind == AlignFieldKind::Enum) {   // 20261005 ZJH 枚举：缺省值在下拉项里
            bool bFound = false;
            for (const auto& item : s.vecEnum) bFound = bFound || item.first == v.toInt();
            CHECK(bFound);
        }
        if (s.eKind == AlignFieldKind::Int || s.eKind == AlignFieldKind::Double) {   // 20261005 ZJH 数值：缺省值在范围里
            CHECK(v.isDouble());
            CHECK(v.toDouble() >= s.dMin);
            CHECK(v.toDouble() <= s.dMax);
            CHECK(s.dMin < s.dMax);
        }
        if (s.eKind == AlignFieldKind::Bool) CHECK(v.isBool());   // 20261005 ZJH 布尔
    }
}

// 20261005 ZJH 一个标定好的槽：H = 0.01 mm/px 的缩放，九宫格步长 20 px（0.2 mm），绕 (500, 600) 转 ±0.5°
qa::CalibInfo makeCalibratedInfo() {
    qa::CalibInfo info;                                   // 20261005 ZJH 结果
    info.bValid = true;                                   // 20261005 ZJH 已标定
    info.h.arrH = {0.01, 0.0, 0.0, 0.0, 0.01, 0.0, 0.0, 0.0, 1.0};   // 20261005 ZJH 像素偏移 → 平台偏移
    info.vBenchImage = qa::Vec2{500.0, 400.0};            // 20261005 ZJH 基准像点
    info.vBenchPlatform = qa::Vec2{12.5, -3.25};          // 20261005 ZJH 旋转中心
    info.axisBench = qa::Axis3{10.0, 20.0, 0.5};          // 20261005 ZJH 标定轴位
    const double adX[9] = {0, 1, 1, 1, 0, -1, -1, -1, 0};  // 20261005 ZJH 九宫格 X 步（走位 0..8）
    const double adY[9] = {0, 1, 0, -1, -1, -1, 0, 1, 1};  // 20261005 ZJH 九宫格 Y 步
    for (int k = 0; k < 9; ++k) {                         // 20261005 ZJH 九宫格九点
        info.arrObjectImg[static_cast<std::size_t>(k)] = qa::Vec2{500.0 + 20.0 * adX[k], 400.0 + 20.0 * adY[k]};
    }
    const double dRad = 0.5 * qa::kPi / 180.0;            // 20261005 ZJH 0.5°
    info.arrObjectImg[9] = qa::Vec2{500.0 + 200.0 * std::sin(dRad), 600.0 - 200.0 * std::cos(dRad)};    // 20261005 ZJH D+
    info.arrObjectImg[10] = qa::Vec2{500.0 - 200.0 * std::sin(dRad), 600.0 - 200.0 * std::cos(dRad)};   // 20261005 ZJH D−
    info.arrObjectImg[11] = qa::Vec2{500.0, 400.0};       // 20261005 ZJH 回到基准
    return info;
}

// 20261005 ZJH 一份两位置的标定记录（槽 0 已标定、槽 1 未标定），步长 0.2 / 0.2 / 0.5
qa::AlignCalibRecord makeRecord() {
    qa::AlignCalibRecord rec = qa::AlignCalibRecord::makeDefault(qa::AlignStoreShape{2, 0});   // 20261005 ZJH 缺省记录
    REQUIRE(rec.vecSlots.size() == 2);
    REQUIRE(rec.vecPositions.size() == 2);
    rec.vecSlots[0].info = makeCalibratedInfo();          // 20261005 ZJH 槽 0 标定好
    rec.vecPositions[0].vImageSize = qa::Vec2{1000.0, 800.0};   // 20261005 ZJH 图像尺寸（算视野）
    return rec;
}

// 20261005 ZJH 按项名前缀找一行（找不到返回空指针）
const AlignInfoRow* findRow(const QVector<AlignInfoRow>& vec, const QString& strPrefix) {
    for (const AlignInfoRow& r : vec) if (r.strItem.startsWith(strPrefix)) return &r;   // 20261005 ZJH 命中
    return nullptr;
}

}  // namespace

TEST_CASE("AlignFieldSpec P1-6a: 字段表的路径全对得上 P1-3 写出的 JSON，枚举缺省在项里、数值缺省在范围里") {
    const QJsonObject joAlign = defaultAlign();   // 20261005 ZJH 结构缺省的段
    const QJsonObject joWs = joAlign.value(QStringLiteral("workstations")).toArray().at(0).toObject();   // 20261005 ZJH 工位
    checkSpecs(alignSystemFieldSpecs(), joAlign.value(QStringLiteral("system")).toObject(), "system");
    checkSpecs(alignWorkstationFieldSpecs(), joWs, "workstation");
    checkSpecs(alignProductFieldSpecs(), defaultProduct(), "product");
    // 20261005 ZJH 位置映射表的每一列
    const QJsonObject joPos = joWs.value(QStringLiteral("positions")).toArray().at(0).toObject();   // 20261005 ZJH 一个位置
    for (int c = 0; c < static_cast<int>(AlignPosCol::Count); ++c) {   // 20261005 ZJH 逐列
        const AlignPosCol eCol = static_cast<AlignPosCol>(c);
        INFO("col=", c);
        CHECK_FALSE(alignJsonGet(joPos, alignPositionColumnPath(eCol)).isUndefined());
        CHECK_FALSE(alignPositionColumnTitle(eCol).isEmpty());
    }
    CHECK(alignPositionColumnPath(AlignPosCol::Count).isEmpty());
    // 20261005 ZJH 补偿类表格的每一格
    const QJsonObject joProd = defaultProduct();
    for (int g = 0; g < qa::kOffsetGroupCount; ++g) {   // 20261005 ZJH 25 组
        for (int a = 0; a < 3; ++a) {                   // 20261005 ZJH X / Y / D
            CHECK(alignJsonGet(joProd, alignOffsetPath(AlignOffsetTable::Offset, g, a)).isDouble());
            CHECK(alignJsonGet(joProd, alignOffsetPath(AlignOffsetTable::Bench, g, a)).isDouble());
            CHECK(alignJsonGet(joProd, alignOffsetPath(AlignOffsetTable::TargetFix, g, a)).isDouble());
        }
        CHECK(alignJsonGet(joProd, QStringLiteral("offsetTips[%1]").arg(g)).isString());
    }
    for (int a = 0; a < 3; ++a) CHECK(alignJsonGet(joProd, alignBaseOffsetPath(a)).isDouble());
    CHECK(alignJsonGet(joProd, alignOffsetPath(AlignOffsetTable::Offset, 25, 0)).isUndefined());   // 20261005 ZJH 只有 25 组
}

TEST_CASE("AlignFieldSpec P1-6a: 补偿上限只约束基础补偿与补偿值 1..25（下料 / 目标固定补偿不受，07 §8.4）") {
    int nAxis = -1;
    CHECK(alignIsLimitedOffsetPath(QStringLiteral("offsets[3][1]"), &nAxis));
    CHECK(nAxis == 1);
    CHECK(alignIsLimitedOffsetPath(QStringLiteral("baseOffset[2]"), &nAxis));
    CHECK(nAxis == 2);
    CHECK_FALSE(alignIsLimitedOffsetPath(QStringLiteral("benchOffsets[0][0]"), &nAxis));
    CHECK_FALSE(alignIsLimitedOffsetPath(QStringLiteral("targetFixOffsets[0][0]"), &nAxis));
    CHECK_FALSE(alignIsLimitedOffsetPath(QStringLiteral("offsets[3]"), &nAxis));
    CHECK_FALSE(alignIsLimitedOffsetPath(QStringLiteral("offsets[3][3]"), &nAxis));   // 20261005 ZJH 没有第 4 轴
    CHECK_FALSE(alignIsLimitedOffsetPath(QStringLiteral("targetOffset[0]"), nullptr));
}

TEST_CASE("AlignFieldSpec P1-6a: JSON 路径读写——嵌套对象与数组、写失败原对象不动、数组不自动加长、路径写错") {
    QJsonObject jo;   // 20261005 ZJH 被改的对象
    REQUIRE(alignJsonSet(&jo, QStringLiteral("comm.regAddress"), QJsonValue(100), nullptr));   // 20261005 ZJH 中间对象不在：新建
    CHECK(alignJsonGet(jo, QStringLiteral("comm.regAddress")).toInt() == 100);
    jo.insert(QStringLiteral("offsets"), QJsonArray{QJsonArray{1.0, 2.0, 3.0}, QJsonArray{4.0, 5.0, 6.0}});
    REQUIRE(alignJsonSet(&jo, QStringLiteral("offsets[1][2]"), QJsonValue(9.5), nullptr));     // 20261005 ZJH 二维下标
    CHECK(alignJsonGet(jo, QStringLiteral("offsets[1][2]")).toDouble() == doctest::Approx(9.5));
    CHECK(alignJsonGet(jo, QStringLiteral("offsets[0][0]")).toDouble() == doctest::Approx(1.0));   // 20261005 ZJH 别的格不动
    const QJsonObject joBefore = jo;   // 20261005 ZJH 失败前的样子
    QString strErr;
    CHECK_FALSE(alignJsonSet(&jo, QStringLiteral("offsets[2][0]"), QJsonValue(1.0), &strErr));   // 20261005 ZJH 越界：不加长
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(alignJsonSet(&jo, QStringLiteral("comm.regAddress.x"), QJsonValue(1.0), &strErr));   // 20261005 ZJH 标量当对象
    CHECK_FALSE(alignJsonSet(&jo, QStringLiteral("comm[0]"), QJsonValue(1.0), &strErr));            // 20261005 ZJH 对象当数组
    CHECK_FALSE(alignJsonSet(&jo, QStringLiteral(""), QJsonValue(1.0), &strErr));                    // 20261005 ZJH 空路径
    CHECK_FALSE(alignJsonSet(&jo, QStringLiteral("a..b"), QJsonValue(1.0), &strErr));                // 20261005 ZJH 空段
    CHECK_FALSE(alignJsonSet(&jo, QStringLiteral("a[x]"), QJsonValue(1.0), &strErr));                // 20261005 ZJH 下标不是数字
    CHECK_FALSE(alignJsonSet(&jo, QStringLiteral("[0]"), QJsonValue(1.0), &strErr));                 // 20261005 ZJH 纯下标段
    CHECK_FALSE(alignJsonSet(nullptr, QStringLiteral("a"), QJsonValue(1.0), &strErr));               // 20261005 ZJH 空指针
    CHECK(jo == joBefore);   // 20261005 ZJH 全部失败，一个字没动
    CHECK(alignJsonGet(jo, QStringLiteral("offsets[9][0]")).isUndefined());
    CHECK(alignJsonGet(jo, QStringLiteral("nope.x")).isUndefined());
    CHECK(alignJsonGet(jo, QStringLiteral("a b")).isUndefined());
}

TEST_CASE("AlignFieldSpec P1-6a: 审计值文本与逐叶比较") {
    CHECK(alignJsonValueText(QJsonValue(150)) == QStringLiteral("150"));
    CHECK(alignJsonValueText(QJsonValue(0.02)) == QStringLiteral("0.02"));
    CHECK(alignJsonValueText(QJsonValue(true)) == QStringLiteral("true"));
    CHECK(alignJsonValueText(QJsonValue(QStringLiteral("bv_plc1"))) == QStringLiteral("bv_plc1"));
    CHECK(alignJsonValueText(QJsonValue(QJsonValue::Undefined)) == QStringLiteral("（未设）"));
    CHECK(alignJsonValueText(QJsonValue(QJsonArray{1, 2})) == QStringLiteral("[1,2]"));
    QJsonObject a;   // 20261005 ZJH 旧
    a.insert(QStringLiteral("x"), 1);
    a.insert(QStringLiteral("arr"), QJsonArray{1, 2, 3});
    a.insert(QStringLiteral("sub"), QJsonObject{{QStringLiteral("k"), QStringLiteral("v")}});
    QJsonObject b = a;   // 20261005 ZJH 新
    b.insert(QStringLiteral("x"), 2);                                                          // 20261005 ZJH 标量改了
    b.insert(QStringLiteral("arr"), QJsonArray{1, 9, 3});                                      // 20261005 ZJH 数组一格改了
    b.insert(QStringLiteral("sub"), QJsonObject{{QStringLiteral("k"), QStringLiteral("w")}});  // 20261005 ZJH 子对象改了
    b.insert(QStringLiteral("added"), true);                                                   // 20261005 ZJH 新键
    const QVector<QString> vec = alignJsonDiffPaths(a, b, QString());
    CHECK(vec == QVector<QString>{QStringLiteral("added"), QStringLiteral("arr[1]"), QStringLiteral("sub.k"), QStringLiteral("x")});
    CHECK(alignJsonDiffPaths(a, a, QString()).isEmpty());
    b.insert(QStringLiteral("arr"), QJsonArray{1, 2});   // 20261005 ZJH 长度不同：整段算一处
    CHECK(alignJsonDiffPaths(a, b, QStringLiteral("root")).contains(QStringLiteral("root.arr")));
}

TEST_CASE("AlignCalibRows P1-6a: 数字文本——非有限数一律「—」") {
    CHECK(alignNumberText(1.23456, 4) == QStringLiteral("1.2346"));
    CHECK(alignNumberText(-0.5, 1) == QStringLiteral("-0.5"));
    CHECK(alignNumberText(std::numeric_limits<double>::quiet_NaN(), 3) == QStringLiteral("—"));
    CHECK(alignNumberText(std::numeric_limits<double>::infinity(), 3) == QStringLiteral("—"));
    CHECK(alignNumberText(-std::numeric_limits<double>::infinity(), 3) == QStringLiteral("—"));
    CHECK(alignCalibSlotTitle(0, 2) == QStringLiteral("位置 1"));
    CHECK(alignCalibSlotTitle(3, 2) == QStringLiteral("位置 2（扩展 1）"));   // 20261005 ZJH c = i + N·e
    CHECK(alignCalibSlotTitle(1, 0) == QStringLiteral("槽 1"));               // 20261005 ZJH 位置数非法：只按槽号说
}

TEST_CASE("AlignCalibRows P1-6a: 标定好的槽——H 九元、B、m、Q、φ 与评价（现算）、诊断逐条，九宫格方向 / 起终点 / 比例 OK") {
    const qa::AlignCalibRecord rec = makeRecord();   // 20261005 ZJH 槽 0 标定好
    CHECK(alignCalibSummary(&rec) == QStringLiteral("已标定 1 / 2 个槽"));
    const QVector<AlignInfoRow> vec = alignCalibRows(rec, 0, 2);
    REQUIRE(findRow(vec, QStringLiteral("状态")));
    CHECK(findRow(vec, QStringLiteral("状态"))->strValue == QStringLiteral("已标定"));
    REQUIRE(findRow(vec, QStringLiteral("H 第 1 行")));
    CHECK(findRow(vec, QStringLiteral("H 第 1 行"))->strValue == QStringLiteral("0.01000000   0.00000000   0.00000000"));
    REQUIRE(findRow(vec, QStringLiteral("旋转中心 B")));
    CHECK(findRow(vec, QStringLiteral("旋转中心 B"))->strValue == QStringLiteral("(12.5000, -3.2500) mm"));
    REQUIRE(findRow(vec, QStringLiteral("基准像点 m")));
    CHECK(findRow(vec, QStringLiteral("基准像点 m"))->strValue == QStringLiteral("(500.000, 400.000) px"));
    REQUIRE(findRow(vec, QStringLiteral("标定轴位 Q")));
    CHECK(findRow(vec, QStringLiteral("标定轴位 Q"))->strValue == QStringLiteral("X 10.0000  Y 20.0000  D 0.5000"));
    REQUIRE(findRow(vec, QStringLiteral("评价（按存档像点现算）")));   // 20261005 ZJH 文件里没有评价：现算
    CHECK(findRow(vec, QStringLiteral("评价（按存档像点现算）"))->bSection);
    for (const char* szRow : {"0 九宫格方向", "2 X 步长一致", "6 起终点", "9 比例 h0/h4", "13 旋转中心误差"}) {   // 20261005 ZJH 这组数据上必然 OK 的几行
        const AlignInfoRow* p = findRow(vec, QString::fromUtf8(szRow));
        INFO("row=", std::string(szRow));
        REQUIRE(p);
        CHECK(p->strVerdict == QStringLiteral("OK"));
        CHECK(p->eTone == AlignTone::Ok);
    }
    REQUIRE(findRow(vec, QStringLiteral("16 视野")));   // 20261005 ZJH 给了图像尺寸：1000 × 0.01 = 10 mm
    CHECK(findRow(vec, QStringLiteral("16 视野"))->strValue == QStringLiteral("10.000 × 8.000 mm"));
    REQUIRE(findRow(vec, QStringLiteral("诊断结论")));
    CHECK(findRow(vec, QStringLiteral("① 九宫格起步方向")));
    CHECK(findRow(vec, QStringLiteral("评价结论")));
    // 20261005 ZJH 12 个像点
    const QVector<AlignInfoRow> vecPts = alignCalibPointRows(rec.vecSlots.at(0).info);
    REQUIRE(vecPts.size() == 12);
    CHECK(vecPts.at(0).strItem == QStringLiteral("P0"));
    CHECK(vecPts.at(1).strValue == QStringLiteral("(520.000, 420.000)"));
    CHECK(vecPts.at(11).strItem == QStringLiteral("P11"));
}

TEST_CASE("AlignCalibRows P1-6a: 没标定的槽只说「未标定」不显示缺省单位阵；没有记录 / 一个都没标定时摘要说清；槽号越界一行说明") {
    qa::AlignCalibRecord rec = makeRecord();   // 20261005 ZJH 槽 1 没标定
    const QVector<AlignInfoRow> vec = alignCalibRows(rec, 1, 2);
    REQUIRE(findRow(vec, QStringLiteral("状态")));
    CHECK(findRow(vec, QStringLiteral("状态"))->strValue == QStringLiteral("未标定"));
    CHECK(findRow(vec, QStringLiteral("状态"))->eTone == AlignTone::Dim);
    CHECK_FALSE(findRow(vec, QStringLiteral("H 第 1 行")));   // 20261005 ZJH 不显示缺省单位阵（会被误读成标好了）
    CHECK(findRow(vec, QStringLiteral("平台步长")));          // 20261005 ZJH 参数照样显示
    CHECK(alignCalibSummary(nullptr) == QStringLiteral("没有这个品种的标定数据"));
    rec.vecSlots[0].info.bValid = false;   // 20261005 ZJH 一个都没标定
    CHECK(alignCalibSummary(&rec).contains(QStringLiteral("还没有标定")));
    const QVector<AlignInfoRow> vecBad = alignCalibRows(rec, 5, 2);
    REQUIRE(vecBad.size() == 1);
    CHECK(vecBad.at(0).strValue.contains(QStringLiteral("没有槽 5")));
}

TEST_CASE("AlignCalibRows P1-6a: NaN——H 里有 NaN 显示「—」、比例判 NG；文件里存的评价优先，算不出的比值显示「算不出（—）」判 NG") {
    qa::AlignCalibRecord rec = makeRecord();   // 20261005 ZJH 槽 0 标定好
    SUBCASE("H 的 h0 是 NaN（坏数据）：现算评价") {
        rec.vecSlots[0].info.h.arrH[0] = std::numeric_limits<double>::quiet_NaN();
        const QVector<AlignInfoRow> vec = alignCalibRows(rec, 0, 2);
        REQUIRE(findRow(vec, QStringLiteral("H 第 1 行")));
        CHECK(findRow(vec, QStringLiteral("H 第 1 行"))->strValue.startsWith(QStringLiteral("—")));
        for (const AlignInfoRow& r : vec) {   // 20261005 ZJH 任何一行都不许出现 nan / inf 字样
            INFO("row=", r.strItem.toStdString(), " value=", r.strValue.toStdString());
            CHECK_FALSE(r.strValue.contains(QStringLiteral("nan"), Qt::CaseInsensitive));
            CHECK_FALSE(r.strValue.contains(QStringLiteral("inf"), Qt::CaseInsensitive));
        }
        const AlignInfoRow* pScale = findRow(vec, QStringLiteral("9 比例 h0/h4"));
        if (pScale) {   // 20261005 ZJH 评价算得出就看第 9 行：NaN 判 NG（BV 判 OK，本库修）
            CHECK(pScale->strValue == QStringLiteral("—"));
            CHECK(pScale->strVerdict == QStringLiteral("NG"));
        } else {        // 20261005 ZJH 算不出：评价结论 NG
            REQUIRE(findRow(vec, QStringLiteral("评价结论")));
            CHECK(findRow(vec, QStringLiteral("评价结论"))->strVerdict == QStringLiteral("NG"));
        }
    }
    SUBCASE("文件里存的评价：比值算不出（NaN）") {
        qa::CalibEvaluation e;   // 20261005 ZJH 存下的评价（其余全 OK）
        e.bGridOk = e.bRotateOk = e.bXStepOk = e.bYStepOk = e.bDiagOk = e.bDMoveOk = e.bStartEndOk = e.bScaleOk = e.bRefineOk = true;
        e.bRatioValid = false;
        e.bRatioOk = false;
        e.dImageRatio = std::numeric_limits<double>::quiet_NaN();
        e.dH0OverH4 = 1.0;
        rec.vecSlots[0].bHasEvaluation = true;
        rec.vecSlots[0].evaluation = e;
        const QVector<AlignInfoRow> vec = alignCalibRows(rec, 0, 2);
        REQUIRE(findRow(vec, QStringLiteral("评价（标定时存下）")));
        const AlignInfoRow* pRatio = findRow(vec, QStringLiteral("7 XY 步长比"));
        REQUIRE(pRatio);
        CHECK(pRatio->strValue == QStringLiteral("算不出（—）"));
        CHECK(pRatio->strVerdict == QStringLiteral("NG"));
        CHECK(pRatio->eTone == AlignTone::Ng);
        REQUIRE(findRow(vec, QStringLiteral("评价结论")));
        CHECK(findRow(vec, QStringLiteral("评价结论"))->strVerdict == QStringLiteral("NG"));   // 20261005 ZJH 有一项不过：结论 NG
    }
}

TEST_CASE("AlignStatusRows P1-6a: 运行页完整表与对位面板简表——格式、语气、没数据的占位") {
    REQUIRE(alignStatusHeaders(false).size() == 13);
    REQUIRE(alignStatusHeaders(true).size() == 6);
    AlignStationStatus a;   // 20261005 ZJH 跑着、对位成功
    a.strWorkstation = QStringLiteral("WS0");
    a.strDisplayName = QStringLiteral("预对位");
    a.bEngineRunning = true;
    a.eLink = AlignLinkState::Online;
    a.nProduct = 1;
    a.strLastCommand = QStringLiteral("FACO");
    a.dtLastCommand = QDateTime(QDate(2026, 10, 5), QTime(13, 4, 5, 678));
    a.dElapsedMs = 12.345;
    a.bHasResult = true;
    a.nResultCode = 1;
    a.bResultOk = true;
    a.bHasOutputs = true;
    a.product = AlignAxisTriple{0.012345, -0.5, 0.25};
    a.platformDisplay = AlignAxisTriple{1, 2, 3};
    a.platformMotion = AlignAxisTriple{4, 5, 6};
    a.axisAbsolute = AlignAxisTriple{100, 200, std::numeric_limits<double>::quiet_NaN()};   // 20261005 ZJH 坏值显示「—」
    a.nRound = 3;
    a.bHasPlatformPos = true;
    a.platformPos = AlignAxisTriple{10, 20, 0.5};
    a.strError = QStringLiteral("没有错误");
    AlignStationStatus b;   // 20261005 ZJH 停着、正在连、还没收到指令
    b.strWorkstation = QStringLiteral("WS1");
    b.eLink = AlignLinkState::Connecting;
    AlignStationStatus c;   // 20261005 ZJH 断开、最近一条不回复
    c.strWorkstation = QStringLiteral("WS2");
    c.eLink = AlignLinkState::Offline;
    c.strLastCommand = QStringLiteral("FXXX");
    c.bHasResult = false;
    const QVector<AlignStatusRow> vecFull = alignStatusRows({a, b, c}, false);
    REQUIRE(vecFull.size() == 3);
    for (const AlignStatusRow& r : vecFull) REQUIRE(r.vecCells.size() == 13);   // 20261005 ZJH 与表头一一对应
    const AlignStatusRow& ra = vecFull.at(0);
    CHECK(ra.vecCells.at(0).strText == QStringLiteral("WS0 预对位"));
    CHECK(ra.vecCells.at(1).eTone == AlignTone::Ok);                                   // 20261005 ZJH 引擎运行
    CHECK(ra.vecCells.at(2).strText == QStringLiteral("002"));                         // 20261005 ZJH 品种 NNN
    CHECK(ra.vecCells.at(3).strText == QStringLiteral("FACO"));
    CHECK(ra.vecCells.at(4).strText == QStringLiteral("OK (1)"));
    CHECK(ra.vecCells.at(4).eTone == AlignTone::Ok);
    CHECK(ra.vecCells.at(5).strText == QStringLiteral("12.3"));                        // 20261005 ZJH 耗时 1 位小数
    CHECK(ra.vecCells.at(6).strText == QStringLiteral("0.0123 / -0.5000 / 0.2500"));  // 20261005 ZJH 偏差 4 位小数
    CHECK(ra.vecCells.at(9).strText == QStringLiteral("100.0000 / 200.0000 / —"));    // 20261005 ZJH NaN 显示「—」
    CHECK(ra.vecCells.at(10).strText == QStringLiteral("3"));
    CHECK(ra.vecCells.at(11).strText == QStringLiteral("10.0000 / 20.0000 / 0.5000"));
    CHECK(ra.vecCells.at(12).strText == QStringLiteral("在线"));
    CHECK(ra.strToolTip.contains(QStringLiteral("13:04:05.678")));
    CHECK(ra.strToolTip.contains(QStringLiteral("没有错误")));
    const AlignStatusRow& rb = vecFull.at(1);
    CHECK(rb.vecCells.at(1).eTone == AlignTone::Dim);                                  // 20261005 ZJH 停止
    CHECK(rb.vecCells.at(2).strText == QStringLiteral("—"));                           // 20261005 ZJH 品种不知道
    CHECK(rb.vecCells.at(3).strText == QStringLiteral("—"));                           // 20261005 ZJH 还没收到指令
    CHECK(rb.vecCells.at(4).eTone == AlignTone::Dim);
    CHECK(rb.vecCells.at(6).strText == QStringLiteral("—"));                           // 20261005 ZJH 没有偏差
    CHECK(rb.vecCells.at(12).strText == QStringLiteral("正在连"));
    CHECK(rb.vecCells.at(12).eTone == AlignTone::Warn);                                // 20261005 ZJH 在重试，不是失败
    const AlignStatusRow& rc = vecFull.at(2);
    CHECK(rc.vecCells.at(4).strText == QStringLiteral("不回复"));
    CHECK(rc.vecCells.at(4).eTone == AlignTone::Warn);
    CHECK(rc.vecCells.at(12).eTone == AlignTone::Ng);                                  // 20261005 ZJH 断开：红
    // 20261005 ZJH 简表
    const QVector<AlignStatusRow> vecCompact = alignStatusRows({a, c}, true);
    REQUIRE(vecCompact.size() == 2);
    REQUIRE(vecCompact.at(0).vecCells.size() == 6);
    CHECK(vecCompact.at(0).vecCells.at(1).strText == QStringLiteral("FACO"));
    CHECK(vecCompact.at(0).vecCells.at(3).strText == QStringLiteral("0.0123 / -0.5000 / 0.2500"));
    CHECK(vecCompact.at(0).vecCells.at(4).strText == QStringLiteral("3"));
    CHECK(vecCompact.at(1).vecCells.at(5).strText == QStringLiteral("断开"));
    CHECK(alignStatusRows({}, true).isEmpty());
    CHECK(alignLinkCell(AlignLinkState::Unknown).eTone == AlignTone::Dim);
}
