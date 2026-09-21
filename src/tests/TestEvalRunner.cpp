// 20260907 ZJH SM Task 11：评测端到端——合成零件 + 6 个合成样本 + 1 张自然图 + 1 张空白负样本，两引擎检出率必须精确 1.0、误检 0
#include <doctest/doctest.h>
#include "EvalConfig.h"
#include "EvalReport.h"
#include "EvalRunner.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QUuid>
#include <HalconCpp.h>
using namespace quartz::app::eval;
using namespace HalconCpp;
namespace {
HImage synthPart() {
    HImage img; img.GenImageConst("byte", 200, 200); img = img.ScaleImage(0.0, 30.0);
    HRegion rect; rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);
    HRegion dot;  dot.GenCircle(70.0, 140.0, 8.0);
    return img.PaintRegion(rect, 220.0, "fill").PaintRegion(dot, 220.0, "fill");
}
}
TEST_CASE("评测端到端: 两引擎在合成用例上检出率 1.0、误检 0、位置误差 < 0.5 px，产出 CSV 与 summary") {
    const QString strDir = QDir::tempPath() + "/quartz_eval_e2e_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir + "/imgs/neg"));
    synthPart().WriteImage("png", 0, (strDir + "/imgs/ref.png").toStdString().c_str());
    HImage blank; blank.GenImageConst("byte", 200, 200);
    blank.WriteImage("png", 0, (strDir + "/imgs/neg/blank.png").toStdString().c_str());
    EvalConfig cfg;
    cfg.strImageRoot = strDir + "/imgs"; cfg.strOutputDir = strDir + "/out"; cfg.lstEngines = {"classic", "generic"};
    EvalCase c; c.strName = "part"; c.strRef = "ref.png"; c.dR1 = 60; c.dC1 = 60; c.dR2 = 140; c.dC2 = 160;
    // 20260921 ZJH 角度窗**显式写进用例**。本用例合成的是 ±30° 的旋转件，原先靠 angleExtent 的缺省
    // （那时是 360°）去覆盖；用户 09-21 把缺省定成「起始角 0 / 角度范围 5」（他产线的姿态窗就是几度），
    // 缺省一收窄，这条评测的检出率从 1.00 掉到 0.43 —— 掉的不是匹配能力，是这条用例在替产品缺省做假设。
    // 评测要钉的是给定角度窗内能不能找到，那个窗就该由用例自己说出来
    c.params = {{"minScore", 0.5}, {"angleStart", -35.0}, {"angleExtent", 70.0}}; c.lstNatural = {"ref.png"}; c.lstNegatives = {"neg/*.png"};
    c.synth.nCount = 6; c.synth.nSeed = 3; c.synth.dRotMin = -30; c.synth.dRotMax = 30; c.synth.dShiftMin = -15; c.synth.dShiftMax = 15; c.synth.dScaleMin = 1; c.synth.dScaleMax = 1;
    // 20260908 ZJH 修复轮 1 Minor 11：第二个用例覆盖各向同性缩放路径（scaleMode=iso），两条引擎共用同一个合成零件
    // 与参考图，只是 modelRoi/params/synth 谱不同——同一份配置里跑两个用例，顺带覆盖 Minor 14 的「case 名不重复」校验
    EvalCase c2; c2.strName = "part-iso"; c2.strRef = "ref.png"; c2.dR1 = 60; c2.dC1 = 60; c2.dR2 = 140; c2.dC2 = 160;
    // 20260908 ZJH 终审 I1：polarity 与 minContrast 两个键原先只有 generic 引擎下发，classic 内联基线固定
    // "use_polarity" / "auto"——把它们钉进这个用例，两条引擎的检出率仍必须精确 1.0，即证明经典路径确实吃进了
    // 这两个键（若 classic 仍走死值，参数不对等就会以「两引擎结果不同」的形式在这条断言上暴露）
    // 20260921 ZJH 同上：本用例合成 ±20°，角度窗显式给 ±25°
    c2.params = {{"minScore", 0.5}, {"angleStart", -25.0}, {"angleExtent", 50.0},
                 {"scaleMode", "iso"}, {"isoScaleMin", 0.8}, {"isoScaleMax", 1.25},
                 {"polarity", "ignore_local_polarity"}, {"minContrast", 5}};
    c2.lstNatural = {"ref.png"};
    c2.synth.nCount = 4; c2.synth.nSeed = 5; c2.synth.dRotMin = -20; c2.synth.dRotMax = 20; c2.synth.dShiftMin = -10; c2.synth.dShiftMax = 10; c2.synth.dScaleMin = 0.9; c2.synth.dScaleMax = 1.1;
    // 20260908 ZJH SM 后续波 W1-2：这个用例采两轮（种子 5 与 6），端到端钉住 EvalRunner 真的按轮生成、按轮播种——
    // 正样本数因此是 1 自然 + 4×2 合成 = 9（下面的断言），而不是单轮的 5
    c2.synth.nSeedRounds = 2;
    cfg.vecCases << c << c2;
    QString strLog; QTextStream out(&strLog);
    QVector<EvalSummary> vec;
    const int nExit = EvalRunner::run(cfg, QCoreApplication::applicationDirPath() + "/plugins/tools", out, &vec);
    INFO(strLog.toStdString());
    CHECK(nExit == 0);
    REQUIRE(vec.size() == 4);   // 2 用例 × 2 引擎
    for (const EvalSummary& s : vec) {
        if (s.strCase == "part") {
            CHECK(s.nPositives == 7); CHECK(s.nFound == 7); CHECK(s.dDetectRate == doctest::Approx(1.0));
            CHECK(s.nNegatives == 1); CHECK(s.nFalsePos == 0);
            CHECK(s.dPosMax < 0.5);
        } else {
            REQUIRE(s.strCase == "part-iso");
            // 20260908 ZJH SM 后续波 W1-2：seedRounds=2 ⇒ 1 自然 + 4×2 合成 = 9（原先单轮时是 5）
            CHECK(s.nPositives == 9); CHECK(s.nFound == 9); CHECK(s.dDetectRate == doctest::Approx(1.0));
            CHECK(s.dPosMax < 0.8);
        }
        CHECK(QFile::exists(strDir + "/out/" + s.strCase + "-" + s.strEngine + ".csv"));
    }
    CHECK(QFile::exists(strDir + "/out/summary.md"));
    CHECK(QFile::exists(strDir + "/out/summary.json"));
    // 20260908 ZJH 修复轮 1 Minor 11：门槛检查——把位置误差 3σ 门槛收紧到 0（不可能通过：任何非零的匹配误差都会
    // 违反它），确认 generic 引擎门槛未过时退出码是 2 且 summary 仍然落盘（门槛判定不阻断报告输出）
    EvalConfig cfgGate = cfg;
    cfgGate.gates.bSet = true;
    cfgGate.gates.dPosErr3SigmaMax = 0.0;
    QString strLogGate; QTextStream outGate(&strLogGate);
    QVector<EvalSummary> vecGate;
    const int nExitGate = EvalRunner::run(cfgGate, QCoreApplication::applicationDirPath() + "/plugins/tools", outGate, &vecGate);
    INFO(strLogGate.toStdString());
    CHECK(nExitGate == 2);
    CHECK(QFile::exists(strDir + "/out/summary.md"));
    // 20260908 ZJH SM 后续波 W1-1：逐用例 gates 覆盖全局。全局仍是上面那条不可能过的 posErr3SigmaMax=0，
    // 但两个用例都写了自己的 gates（EvalGates 的缺省值本身就是「恒过」：检出率下限 0、误检率上限 1、两个 3σ
    // 上限 1e9），退出码必须重新变回 0——这正是「用例级存在就整段覆盖全局」的判据：若还按全局判，这一跑仍是 2。
    // 同时把第二个用例设成 compareToClassic=false：它退出「通用不劣于经典」的比较，但两条引擎照跑、照出汇总与
    // CSV（下面仍然要求 4 份汇总与 4 份 CSV 都在），而不是被整个跳过
    EvalConfig cfgCaseGate = cfgGate;
    for (EvalCase& ec : cfgCaseGate.vecCases) ec.gates.bSet = true;
    cfgCaseGate.vecCases[1].bCompareToClassic = false;
    QString strLogCase; QTextStream outCase(&strLogCase);
    QVector<EvalSummary> vecCase;
    const int nExitCase = EvalRunner::run(cfgCaseGate, QCoreApplication::applicationDirPath() + "/plugins/tools", outCase, &vecCase);
    INFO(strLogCase.toStdString());
    CHECK(nExitCase == 0);
    REQUIRE(vecCase.size() == 4);   // 2 用例 × 2 引擎：compareToClassic=false 只退出比较，不少跑任何一条引擎
    for (const EvalSummary& s : vecCase) CHECK(QFile::exists(strDir + "/out/" + s.strCase + "-" + s.strEngine + ".csv"));
    QDir(strDir).removeRecursively();
}

// 20260908 ZJH 收尾波 C4：经典引擎补上「与通用侧 validate 对等」的参数钳制与枚举校验后，这条用例钉住两件事——
// ① 数值键越界（numMatches=0）被钳到通用侧的 varMin=1，不抛异常、照常找得到；② 枚举键非法不钳成缺省值，
// 而是训练失败并在文案里点名键。只跑 classic 一条引擎：本用例测的是经典引擎自己读参数的那段，不依赖插件目录，
// 也就不会因为 ShapeMatch 插件没编出来而误红
TEST_CASE("评测经典引擎参数钳制: numMatches=0 钳到 1 不抛异常；非法 polarity 拒绝训练并点名键") {
    const QString strDir = QDir::tempPath() + "/quartz_eval_clamp_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    REQUIRE(QDir().mkpath(strDir + "/imgs"));
    synthPart().WriteImage("png", 0, (strDir + "/imgs/ref.png").toStdString().c_str());
    EvalConfig cfg;
    cfg.strImageRoot = strDir + "/imgs"; cfg.strOutputDir = strDir + "/out"; cfg.lstEngines = {"classic"};
    EvalCase c; c.strName = "clamp"; c.strRef = "ref.png"; c.dR1 = 60; c.dC1 = 60; c.dR2 = 140; c.dC2 = 160;
    // 20260908 ZJH numMatches=0 在 HALCON 语义里是「返回全部实例」，而通用侧 ParamSet::validate 按 varMin=1 钳成 1；
    // 钳制补齐前经典引擎原样把 0 传进 Find*ShapeModel 的 NumMatches 槽位，两条引擎的 count 列口径就分叉了
    c.params = {{"minScore", 0.5}, {"numMatches", 0}};
    c.lstNatural = {"ref.png"};   // 只有一张自然图（参考图自身），不配合成谱：本用例不关心误差统计
    cfg.vecCases << c;
    QString strLog; QTextStream out(&strLog);
    QVector<EvalSummary> vec;
    const int nExit = EvalRunner::run(cfg, QCoreApplication::applicationDirPath() + "/plugins/tools", out, &vec);
    INFO(strLog.toStdString());
    CHECK(nExit == 0);            // 没有 generic 行、gates 未设 ⇒ 门槛判定全不触发，正常跑完就是 0
    REQUIRE(vec.size() == 1);
    CHECK(vec[0].nPositives == 1);
    CHECK(vec[0].nFound == 1);    // 参考图找自己：钳到 1 之后仍然至少有一个实例
    // 20260908 ZJH 非法枚举**不**钳成缺省值，直接拒绝：train() 返回 false ⇒ run() 退出码 1，且文案必须点名
    // polarity 这个键——否则用户只看到一句 HALCON 报文，看不出是配置里哪个键写错了
    EvalConfig cfgBad = cfg;
    cfgBad.vecCases[0].params.insert(QStringLiteral("polarity"), QStringLiteral("ignore_everything"));
    QString strLogBad; QTextStream outBad(&strLogBad);
    const int nExitBad = EvalRunner::run(cfgBad, QCoreApplication::applicationDirPath() + "/plugins/tools", outBad, nullptr);
    INFO(strLogBad.toStdString());
    CHECK(nExitBad == 1);
    CHECK(strLogBad.contains(QStringLiteral("polarity")));
    QDir(strDir).removeRecursively();
}
