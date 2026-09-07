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
    cfg.vecCases << c;
    QString strLog; QTextStream out(&strLog);
    QVector<EvalSummary> vec;
    const int nExit = EvalRunner::run(cfg, QCoreApplication::applicationDirPath() + "/plugins/tools", out, &vec);
    INFO(strLog.toStdString());
    CHECK(nExit == 0);
    REQUIRE(vec.size() == 2);
    for (const EvalSummary& s : vec) {
        CHECK(s.nPositives == 7); CHECK(s.nFound == 7); CHECK(s.dDetectRate == doctest::Approx(1.0));
        CHECK(s.nNegatives == 1); CHECK(s.nFalsePos == 0);
        CHECK(s.dPosMax < 0.5);
        CHECK(QFile::exists(strDir + "/out/part-" + s.strEngine + ".csv"));
    }
    CHECK(QFile::exists(strDir + "/out/summary.md"));
    CHECK(QFile::exists(strDir + "/out/summary.json"));
    QDir(strDir).removeRecursively();
}
