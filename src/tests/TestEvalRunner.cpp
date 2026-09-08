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
    c.params = {{"minScore", 0.5}}; c.lstNatural = {"ref.png"}; c.lstNegatives = {"neg/*.png"};
    c.synth.nCount = 6; c.synth.nSeed = 3; c.synth.dRotMin = -30; c.synth.dRotMax = 30; c.synth.dShiftMin = -15; c.synth.dShiftMax = 15; c.synth.dScaleMin = 1; c.synth.dScaleMax = 1;
    // 20260908 ZJH 修复轮 1 Minor 11：第二个用例覆盖各向同性缩放路径（scaleMode=iso），两条引擎共用同一个合成零件
    // 与参考图，只是 modelRoi/params/synth 谱不同——同一份配置里跑两个用例，顺带覆盖 Minor 14 的「case 名不重复」校验
    EvalCase c2; c2.strName = "part-iso"; c2.strRef = "ref.png"; c2.dR1 = 60; c2.dC1 = 60; c2.dR2 = 140; c2.dC2 = 160;
    // 20260908 ZJH 终审 I1：polarity 与 minContrast 两个键原先只有 generic 引擎下发，classic 内联基线固定
    // "use_polarity" / "auto"——把它们钉进这个用例，两条引擎的检出率仍必须精确 1.0，即证明经典路径确实吃进了
    // 这两个键（若 classic 仍走死值，参数不对等就会以「两引擎结果不同」的形式在这条断言上暴露）
    c2.params = {{"minScore", 0.5}, {"scaleMode", "iso"}, {"isoScaleMin", 0.8}, {"isoScaleMax", 1.25},
                 {"polarity", "ignore_local_polarity"}, {"minContrast", 5}};
    c2.lstNatural = {"ref.png"};
    c2.synth.nCount = 4; c2.synth.nSeed = 5; c2.synth.dRotMin = -20; c2.synth.dRotMax = 20; c2.synth.dShiftMin = -10; c2.synth.dShiftMax = 10; c2.synth.dScaleMin = 0.9; c2.synth.dScaleMax = 1.1;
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
            CHECK(s.nPositives == 5); CHECK(s.nFound == 5); CHECK(s.dDetectRate == doctest::Approx(1.0));   // 1 自然 + 4 合成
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
