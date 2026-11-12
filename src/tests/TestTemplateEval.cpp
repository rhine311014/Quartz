// 20261011 ZJH Q2c-T7：离线评估与回测作业的用例（设计 §6.2）。真形状匹配插件 + 合成图：
// 流程拷贝的三处改动；线上 / 候选在同一张图上各自的分数、候选只写候选主干（产线那份指纹不变）；候选框在空白处训练图过不了；
// 回测作业跑完发结果（坏图记错误、判据跳过它）、停止在两张之间生效、忙时拒第二个。
#include <doctest/doctest.h>
#include <cmath>   // 20261026 ZJH P2-t2：std::isfinite
#include "BacktestJudge.h"
#include "PluginHost.h"
#include "TemplateAuto.h"   // 20261112 ZJH P1b I1：templateAutoValues（回测样本角度 → 自动角度范围）
#include "TemplateEval.h"
#include "TemplateVersions.h"   // vision::fileMd5
#include "ToolRegistry.h"

#include <HalconCpp.h>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QTimer>
#include <QUuid>

using namespace quartz;
using namespace quartz::vision;
using namespace quartz::ui;
using namespace HalconCpp;

namespace {
ToolRegistry& evalReg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}
struct EvalDir {
    QString strDir = QDir::tempPath() + QStringLiteral("/quartz_tpleval_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    EvalDir() { QDir().mkpath(strDir); }
    ~EvalDir() { QDir(strDir).removeRecursively(); }
    QString path(const char* sz) const { return strDir + QLatin1Char('/') + QString::fromUtf8(sz); }
};
// 20261011 ZJH 合成零件（同 TestShapeMatchReuse）
HImage evalPart() {
    HImage img;
    img.GenImageConst("byte", 200, 200);
    img = img.ScaleImage(0.0, 30.0);
    HRegion rect;
    rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);
    HRegion dot;
    dot.GenCircle(70.0, 140.0, 8.0);
    img = img.PaintRegion(rect, 220.0, "fill");
    img = img.PaintRegion(dot, 220.0, "fill");
    return img;
}
QVariantMap evalRoi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
// 20261011 ZJH 图像源（文件夹来源，故意不读帧）→ 形状匹配（线上参数：参考图 A、模型框 (60,60)-(140,160)）
Flow evalFlow(const QString& strRefA) {
    Flow f;
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    src.params.set(QStringLiteral("source"), QStringLiteral("folder"));
    FlowNode sm;
    sm.strName = QStringLiteral("形状匹配");
    sm.strType = QStringLiteral("ShapeMatch");
    sm.params.set(QStringLiteral("refImage"), strRefA);
    sm.params.set(QStringLiteral("modelRoi"), evalRoi(60, 60, 140, 160));
    sm.params.set(QStringLiteral("minScore"), 0.5);
    f.nodes << src << sm;
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("形状匹配")};
    return f;
}
EvalTarget evalTarget(const Flow& f, const QVariantMap& overrides) {
    EvalTarget t;
    t.flow = f;
    t.strStation = QStringLiteral("工位1");
    t.strNode = QStringLiteral("形状匹配");
    t.overrides = overrides;
    t.strScoresKey = QStringLiteral("scores");
    t.dThreshold = 0.7;
    return t;
}
// 20261011 ZJH 等回测作业的结果（最多 nMs 毫秒）
bool waitBacktest(TemplateBacktestJob& job, BacktestInputs* pOut, int nMs) {
    QEventLoop loop;
    bool bGot = false;
    QObject::connect(&job, &TemplateBacktestJob::backtestFinished, &loop, [&](const BacktestInputs& in) {
        *pOut = in;
        bGot = true;
        loop.quit();
    });
    QTimer::singleShot(nMs, &loop, &QEventLoop::quit);
    loop.exec();
    return bGot;
}
// 20261112 ZJH 两件并排的图（400 × 200）：右半（列 +200）一件原样、分数最高；左半一件绕模型中心 (100, 110) 转了 180°，圆点缩小一圈（分数略低）
HImage twinRotatedImage() {
    HImage twin;
    twin.GenImageConst("byte", 400, 200);
    twin = twin.ScaleImage(0.0, 30.0);
    HRegion rectB; rectB.GenRectangle1(80.0, 270.0, 119.0, 329.0);   // 20261112 ZJH 右件：与参考图同形，整体右移 200 列
    HRegion dotB; dotB.GenCircle(70.0, 340.0, 8.0);
    twin = twin.PaintRegion(rectB, 220.0, "fill");
    twin = twin.PaintRegion(dotB, 220.0, "fill");
    HRegion rectA; rectA.GenRectangle1(81.0, 91.0, 120.0, 150.0);   // 20261112 ZJH 左件：矩形绕 (100, 110) 转 180°
    HRegion dotA; dotA.GenCircle(130.0, 80.0, 5.0);                  // 20261112 ZJH 圆点转到 (130, 80)，半径缩小
    twin = twin.PaintRegion(rectA, 220.0, "fill");
    twin = twin.PaintRegion(dotA, 220.0, "fill");
    return twin;
}
// 20261112 ZJH 穴位模式的节点参数覆盖：1 号穴在左件（转了的那件）、2 号穴在右件；角度窗放到整圈
QVariantMap twinCavityOverrides() {
    return {{QStringLiteral("cavities"), QStringLiteral("[{\"r\":100,\"c\":110},{\"r\":100,\"c\":310}]")},
            {QStringLiteral("numMatches"), 4},
            {QStringLiteral("angleStart"), -180.0},
            {QStringLiteral("angleExtent"), 360.0}};
}
}   // namespace

TEST_CASE("Q2c-T7 评估：流程拷贝改图像源为相机、目标节点换参并启用、原流程不动") {
    Flow f = evalFlow(QStringLiteral("D:/a.png"));
    f.nodes[1].bEnabled = false;
    const Flow g = prepareEvalFlow(f, QStringLiteral("形状匹配"), QVariantMap{{QStringLiteral("minScore"), 0.2}});
    CHECK(g.node(QStringLiteral("图像源"))->params.value(QStringLiteral("source")).toString() == QStringLiteral("camera"));
    CHECK(g.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.2));
    CHECK(g.node(QStringLiteral("形状匹配"))->bEnabled);
    CHECK(f.node(QStringLiteral("图像源"))->params.value(QStringLiteral("source")).toString() == QStringLiteral("folder"));   // 20261011 ZJH 原流程不动
    CHECK(f.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.5));
}

TEST_CASE("Q2c-T7 评估：线上与候选在同一张图上各自的分数；候选只写候选主干；候选框在空白处过不了") {
    EvalDir d;
    const QString strA = d.path("形状匹配.ref.png");
    const QString strB = d.path("形状匹配.v2-x.ref.png");
    evalPart().WriteImage("png", 0, strA.toStdString().c_str());
    evalPart().WriteImage("png", 0, strB.toStdString().c_str());
    const Flow f = evalFlow(strA);
    LocalTemplateEvaluator ev(evalReg());
    const EvalOutcome on = ev.evaluate(evalTarget(f, {}), evalPart());
    INFO(on.strError.toStdString());
    REQUIRE(on.bRan);
    CHECK(on.bFound);
    CHECK(on.dScore > 0.9);
    REQUIRE(QFile::exists(d.path("形状匹配.ref.gshm")));   // 20261011 ZJH 线上那份模型（产线主干）
    const QString strLineMd5 = fileMd5(d.path("形状匹配.ref.gshm"));
    const EvalOutcome cand = ev.evaluate(evalTarget(f, {{QStringLiteral("refImage"), strB}, {QStringLiteral("modelRoi"), evalRoi(60, 60, 140, 170)}}), evalPart());
    INFO(cand.strError.toStdString());
    REQUIRE(cand.bRan);
    CHECK(cand.bFound);
    CHECK(QFile::exists(d.path("形状匹配.v2-x.ref.gshm")));          // 20261011 ZJH 候选模型落在候选主干下
    CHECK(fileMd5(d.path("形状匹配.ref.gshm")) == strLineMd5);       // 20261011 ZJH 产线那份一个字节没动
    // 20261011 ZJH 候选框在左上角空白处：训练图上过不了（训不出模型或找不到）
    const QString strC = d.path("形状匹配.v3-y.ref.png");
    evalPart().WriteImage("png", 0, strC.toStdString().c_str());
    const EvalOutcome blank = ev.evaluate(evalTarget(f, {{QStringLiteral("refImage"), strC}, {QStringLiteral("modelRoi"), evalRoi(2, 2, 30, 30)}}), evalPart());
    CHECK_FALSE((blank.bRan && blank.bFound));
}

// 20261026 ZJH P2-t2：评估结果带这一件的角度、个数、目标节点耗时（效果条的针与「查找 x ms」）
// 20261105 ZJH P6-2：几何定位（找圆 / Blob）不看分数——按对位端口的口径判找到（状态 Ok、x / y 有、ok 不假、count > 0），读出位置；空白图没找到
TEST_CASE("P6-2 evaluation of geometric locators: found by the assembly port's rule, position read through the locator keys") {
    HImage img;   // 20261105 ZJH 暗底上一个亮圆（圆心 行 100、列 120，半径 30）
    img.GenImageConst("byte", 240, 240);
    img = img.ScaleImage(0.0, 30.0);
    HRegion disc;
    disc.GenCircle(100.0, 120.0, 30.0);
    img = img.PaintRegion(disc, 220.0, "fill");
    HImage blank;
    blank.GenImageConst("byte", 240, 240);
    LocalTemplateEvaluator ev(evalReg());
    const auto fnTarget = [](const FlowNode& mark, const QString& strX, const QString& strY, const QString& strCount) {
        Flow f;
        FlowNode src;
        src.strName = QStringLiteral("图像源");
        src.strType = QStringLiteral("ImageSource");
        src.params.set(QStringLiteral("source"), QStringLiteral("folder"));
        f.nodes << src << mark;
        f.edges << FlowEdge{QStringLiteral("图像源"), mark.strName};
        EvalTarget t;
        t.flow = f;
        t.strStation = QStringLiteral("装配1·对象1");
        t.strNode = mark.strName;
        t.bLocator = true;
        t.strXKey = strX;
        t.strYKey = strY;
        t.strCountKey = strCount;
        t.dThreshold = 0.5;
        return t;
    };
    {   // 20261105 ZJH 找圆：圆心
        FlowNode c;
        c.strName = QStringLiteral("Mark");
        c.strType = QStringLiteral("FindCircle");
        c.params.set(QStringLiteral("circleRoi"), QVariantMap{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 120.0}, {QStringLiteral("radius"), 30.0}});
        const EvalTarget t = fnTarget(c, QStringLiteral("col"), QStringLiteral("row"), QString());
        const EvalOutcome o = ev.evaluate(t, img);
        INFO(o.strError.toStdString());
        REQUIRE(o.bRan);
        CHECK(o.bFound);
        CHECK(std::abs(o.dX - 120.0) < 1.0);
        CHECK(std::abs(o.dY - 100.0) < 1.0);
        CHECK_FALSE(std::isfinite(o.dAngleDeg));   // 20261105 ZJH 找圆不出角度
        CHECK(o.dScore == 1.0);
        const EvalOutcome none = ev.evaluate(t, blank);
        CHECK_FALSE(none.bFound);
        // 20261105 ZJH 变异补漏：节点自己判 NG（直径上限 10 px，这个圆 60 px）——位置照读、算没找到（同端口：ok 为假不算）
        FlowNode cNg = c;
        cNg.params.set(QStringLiteral("diameterMax"), 10.0);
        const EvalOutcome ng = ev.evaluate(fnTarget(cNg, QStringLiteral("col"), QStringLiteral("row"), QString()), img);
        INFO(ng.strError.toStdString());
        REQUIRE(ng.bRan);
        CHECK_FALSE(ng.bFound);
        CHECK(std::abs(ng.dX - 120.0) < 1.0);
    }
    {   // 20261105 ZJH Blob：最大斑的中心；一个斑都没有 = 没找到（跑成了）
        FlowNode b;
        b.strName = QStringLiteral("Mark");
        b.strType = QStringLiteral("Blob");
        b.params.set(QStringLiteral("shape"), QStringLiteral("rect1"));
        b.params.set(QStringLiteral("roiRect1"), QVariantMap{{QStringLiteral("r1"), 0.0}, {QStringLiteral("c1"), 0.0}, {QStringLiteral("r2"), 239.0}, {QStringLiteral("c2"), 239.0}});
        b.params.set(QStringLiteral("grayMin"), 128);
        b.params.set(QStringLiteral("grayMax"), 255);
        const EvalTarget t = fnTarget(b, QStringLiteral("col"), QStringLiteral("row"), QStringLiteral("count"));
        const EvalOutcome o = ev.evaluate(t, img);
        INFO(o.strError.toStdString());
        REQUIRE(o.bRan);
        CHECK(o.bFound);
        CHECK(o.nCount == 1);
        CHECK(std::abs(o.dX - 120.0) < 1.0);
        CHECK(std::abs(o.dY - 100.0) < 1.0);
        const EvalOutcome none = ev.evaluate(t, blank);
        INFO(none.strError.toStdString());
        CHECK_FALSE(none.bFound);
        CHECK(none.nCount == 0);
    }
}

// 20261106 ZJH 现场简化 P1b：要收集实例时（多处匹配诊断），按 rows / cols / scores 收回各实例、分数从高到低；不要时一个不收
TEST_CASE("FieldSimplify P1b evaluation collects the instances when asked: two identical parts side by side come back as two, highest score first") {
    EvalDir d;
    const QString strA = d.path("形状匹配.ref.png");
    evalPart().WriteImage("png", 0, strA.toStdString().c_str());
    // 20261106 ZJH 400×200 的图：左半原样一件，右半平移 200 列再一件
    HImage twin;
    twin.GenImageConst("byte", 400, 200);
    twin = twin.ScaleImage(0.0, 30.0);
    for (double dOff : {0.0, 200.0}) {
        HRegion rect;
        rect.GenRectangle1(80.0, 70.0 + dOff, 119.0, 129.0 + dOff);
        HRegion dot;
        dot.GenCircle(70.0, 140.0 + dOff, 8.0);
        twin = twin.PaintRegion(rect, 220.0, "fill");
        twin = twin.PaintRegion(dot, 220.0, "fill");
    }
    LocalTemplateEvaluator ev(evalReg());
    EvalTarget t = evalTarget(evalFlow(strA), {{QStringLiteral("numMatches"), 4}});
    t.nCollectInstances = 4;
    const EvalOutcome o = ev.evaluate(t, twin);
    INFO(o.strError.toStdString());
    REQUIRE(o.bRan);
    REQUIRE(o.vecInstances.size() == 2);
    CHECK(o.vecInstances.at(0).dScore >= o.vecInstances.at(1).dScore);   // 20261106 ZJH 高分在前
    CHECK(o.vecInstances.at(1).dScore > 0.9);                           // 20261106 ZJH 两件一模一样
    // 20261106 ZJH 两件各在一半（原点 = 训练框重心，列 110 / 310）
    const double dC0 = o.vecInstances.at(0).dCol, dC1 = o.vecInstances.at(1).dCol;
    CHECK(std::abs(std::min(dC0, dC1) - 110.0) < 2.0);
    CHECK(std::abs(std::max(dC0, dC1) - 310.0) < 2.0);
    // 20261106 ZJH 不要收集：一个不收
    const EvalOutcome none = ev.evaluate(evalTarget(evalFlow(strA), {{QStringLiteral("numMatches"), 4}}), twin);
    REQUIRE(none.bRan);
    CHECK(none.vecInstances.isEmpty());
}

// 20261112 ZJH 用户走查现象 E：示教了穴位后，节点把 row / col / angle 写成「第一个有料的穴」那一件，而评估的分数取各穴里的最大值——
// 状态行的分数与角度（和平移红框用的位置）来自不同的件。评估要让分数、角度、位置都取同一个实例：分数最高的那个
TEST_CASE("fix E evaluation with taught cavities: score, angle and position all come from the same instance (the one the line takes: the first cavity holding a part)") {
    EvalDir d;
    const QString strA = d.path("形状匹配.ref.png");
    evalPart().WriteImage("png", 0, strA.toStdString().c_str());
    const HImage twin = twinRotatedImage();   // 20261112 ZJH 右件原样（分数最高）、左件转了 180°（分数略低）
    LocalTemplateEvaluator ev(evalReg());
    // 20261112 ZJH 1 号穴在左件（转了的那件）、2 号穴在右件：节点的标量取 1 号穴那一件
    EvalTarget t = evalTarget(evalFlow(strA), twinCavityOverrides());
    t.nCollectInstances = 4;   // 20261112 ZJH 顺带收各实例：用它核对哪个分数最高
    const EvalOutcome o = ev.evaluate(t, twin);
    INFO(o.strError.toStdString());
    REQUIRE(o.bRan);
    REQUIRE(o.vecInstances.size() == 2);
    const auto& best = o.vecInstances.at(0);    // 20261112 ZJH 分数最高的那个实例（已按分数从高到低排）
    const auto& other = o.vecInstances.at(1);
    INFO("best=(" << best.dRow << "," << best.dCol << ") s=" << best.dScore << " other=(" << other.dRow << "," << other.dCol << ") s=" << other.dScore << " angle=" << o.dAngleDeg << " x=" << o.dX << " y=" << o.dY << " score=" << o.dScore);
    REQUIRE(best.dScore > other.dScore + 0.01);   // 20261112 ZJH 夹具自检：两件分数确实不同
    // 20261112 ZJH 遗留修 4（用户 11-12 定）：显示改成「产线下游取的那一件」——穴位模式下是第一个有料的穴（1 号穴 = 转了的左件，过门限），
    // 分数、位置、角度三样都取它（仍然同一个实例，走查现象 E 要的「不来自不同的件」照旧成立；原来取最高分那件）
    CHECK(o.dScore == doctest::Approx(other.dScore));           // 20261112 ZJH 分数 = 1 号穴那件的
    CHECK(std::abs(o.dX - other.dCol) < 1.0);                   // 20261112 ZJH 位置 = 1 号穴那件的
    CHECK(std::abs(o.dY - other.dRow) < 1.0);
    CHECK(std::abs(std::abs(o.dAngleDeg) - 180.0) < 20.0);      // 20261112 ZJH 角度 = 1 号穴那件的（转了 180°）
    // 20261112 ZJH P1b I1：显示用的是最高分那一件，但「所有找到的实例里最大的 |角|」要覆盖到转了 180° 的左件（自动角度范围用它）
    CHECK(std::abs(o.dMaxAbsAngleDeg) > 170.0);
}

// 20261112 ZJH P1b I1（评审：评估换实例会让训练写进产线的自动角度范围变窄）：穴位模式、两件一件 0° 一件 180°——回测样本给自动角度范围的那个量
// 必须是「这张图上所有找到的实例里最大的 |角|」，范围才盖得住转了 180° 的那件；单实例（一件 0°）行为与改动前一致（半宽 10°）
TEST_CASE("P1b I1 auto angle range from a backtest: two parts at 0 and 180 degrees give a range that covers 180; a single part at 0 degrees keeps the old +-10") {
    EvalDir d;
    const QString strA = d.path("形状匹配.ref.png");
    const QString strB = d.path("形状匹配.v2-x.ref.png");
    evalPart().WriteImage("png", 0, strA.toStdString().c_str());
    evalPart().WriteImage("png", 0, strB.toStdString().c_str());
    const QString strTwin = d.strDir + QStringLiteral("/两件.png");
    twinRotatedImage().WriteImage("png", 0, strTwin.toStdString().c_str());
    const QString strOne = d.strDir + QStringLiteral("/一件.png");
    evalPart().WriteImage("png", 0, strOne.toStdString().c_str());
    const Flow f = evalFlow(strA);
    // 20261112 ZJH 回测一次：候选 = 带这批覆盖的节点；训练图 = 一件原样的图（候选在训练图上必须找得到，样本才会跑）；样本 = strSample 那张
    const auto fnAutoOf = [&](const QVariantMap& overrides, const QString& strSample) {
        BacktestRequest req;
        req.bHasOnline = false;
        QVariantMap ov = overrides;
        ov.insert(QStringLiteral("refImage"), strB);
        req.candidate = evalTarget(f, ov);
        req.hoTrain = evalPart();
        req.strTrainLabel = QStringLiteral("训练图");
        req.lstSamples = QStringList{strSample};
        req.roi = evalRoi(60, 60, 140, 160);
        req.strWhat = QStringLiteral("工件");
        TemplateBacktestJob job(std::make_unique<LocalTemplateEvaluator>(evalReg()));
        REQUIRE(job.startBacktest(req));
        BacktestInputs in;
        REQUIRE(waitBacktest(job, &in, 120000));
        INFO(in.train.strError.toStdString());
        REQUIRE(in.train.bFound);
        REQUIRE(in.samples.size() == 1);
        REQUIRE(in.samples[0].bNewFound);
        return templateAutoValues(in);
    };
    const TemplateAutoValues avTwin = fnAutoOf(twinCavityOverrides(), strTwin);
    INFO("start=" << avTwin.dAngleStart << " extent=" << avTwin.dAngleExtent);
    CHECK(avTwin.bAngle);
    CHECK(avTwin.dAngleStart <= -175.0);       // 20261112 ZJH 范围盖住 ±180°（改前：只看显示用的那一件，半宽只有 10°）
    CHECK(avTwin.dAngleExtent >= 350.0);
    const TemplateAutoValues avOne = fnAutoOf(QVariantMap{{QStringLiteral("angleStart"), -180.0}, {QStringLiteral("angleExtent"), 360.0}}, strOne);
    CHECK(avOne.dAngleStart == doctest::Approx(-10.0));   // 20261112 ZJH 单件 0°：与改动前一致（至少 ±10°）
    CHECK(avOne.dAngleExtent == doctest::Approx(20.0));
}

TEST_CASE("P2-t2 evaluation carries the angle, the count and the node time") {
    EvalDir d;
    const QString strA = d.path("形状匹配.ref.png");
    evalPart().WriteImage("png", 0, strA.toStdString().c_str());
    LocalTemplateEvaluator ev(evalReg());
    const EvalOutcome on = ev.evaluate(evalTarget(evalFlow(strA), {}), evalPart());
    INFO(on.strError.toStdString());
    REQUIRE(on.bRan);
    CHECK(std::isfinite(on.dAngleDeg));
    CHECK(std::abs(on.dAngleDeg) < 1.0);   // 20261026 ZJH 同一张图：角度约 0
    CHECK(on.nCount >= 1);
    CHECK(on.nUs > 0);
    CHECK(on.dThreshold > 0.0);   // 20261026 ZJH 评审 I4：带着判「找到」用的门限
    // 20261026 ZJH 空白图：没有实例、没有角度，耗时照记
    HalconCpp::HImage blank;
    blank.GenImageConst("byte", evalPart().Width().L(), evalPart().Height().L());
    const EvalOutcome none = ev.evaluate(evalTarget(evalFlow(strA), {}), blank);
    INFO(none.strError.toStdString());
    REQUIRE(none.bRan);
    CHECK_FALSE(none.bFound);
    CHECK(none.nCount == 0);
    CHECK_FALSE(std::isfinite(none.dAngleDeg));
    CHECK(none.nUs > 0);
}

TEST_CASE("Q2c-T7 回测作业：跑完发结果、坏图记错误被跳过、判据通过；忙时拒第二个；停止在两张之间生效") {
    EvalDir d;
    const QString strA = d.path("形状匹配.ref.png");
    const QString strB = d.path("形状匹配.v2-x.ref.png");
    evalPart().WriteImage("png", 0, strA.toStdString().c_str());
    evalPart().WriteImage("png", 0, strB.toStdString().c_str());
    QStringList lstSamples;
    for (int i = 0; i < 3; ++i) {
        const QString s = d.strDir + QStringLiteral("/样本%1.png").arg(i);
        evalPart().WriteImage("png", 0, s.toStdString().c_str());
        lstSamples << s;
    }
    {
        QFile bad(d.path("坏.png"));
        REQUIRE(bad.open(QIODevice::WriteOnly));
        bad.write("这不是一张图");
    }
    lstSamples << d.path("坏.png");
    const Flow f = evalFlow(strA);
    BacktestRequest req;
    req.bHasOnline = true;
    req.online = evalTarget(f, {});
    req.candidate = evalTarget(f, {{QStringLiteral("refImage"), strB}, {QStringLiteral("modelRoi"), evalRoi(60, 60, 140, 170)}});
    req.hoTrain = evalPart();
    req.strTrainLabel = QStringLiteral("当前帧");
    req.lstSamples = lstSamples;
    req.roi = evalRoi(60, 60, 140, 170);
    req.strWhat = QStringLiteral("工件");
    TemplateBacktestJob job(std::make_unique<LocalTemplateEvaluator>(evalReg()));
    int nProgress = 0;
    QObject::connect(&job, &TemplateBacktestJob::progress, &job, [&nProgress](int, int) { ++nProgress; });
    REQUIRE(job.startBacktest(req));
    CHECK(job.busy());
    CHECK_FALSE(job.startBacktest(req));   // 20261011 ZJH 忙：拒
    BacktestInputs in;
    REQUIRE(waitBacktest(job, &in, 120000));
    CHECK_FALSE(job.busy());
    CHECK(in.train.bFound);
    REQUIRE(in.samples.size() == 4);
    CHECK(in.samples[0].bOldFound);
    CHECK(in.samples[0].bNewFound);
    CHECK_FALSE(in.samples[3].strError.isEmpty());   // 20261011 ZJH 坏图：读图失败
    CHECK_FALSE(in.samples[3].bOldRan);
    CHECK(nProgress == 1 + 4 + 4);                    // 20261011 ZJH 训练图一次 + 线上一批 + 候选一批
    const BacktestResult r = judgeBacktest(in);
    CHECK(r.bPass);
    CHECK(r.nSkipped == 1);
    CHECK(r.nNewFound == 3);
    // 20261011 ZJH 停止：开跑立刻停，训练图之后就收手
    REQUIRE(job.startBacktest(req));
    job.stop();
    BacktestInputs in2;
    REQUIRE(waitBacktest(job, &in2, 120000));
    CHECK(in2.bStopped);
    CHECK(judgeBacktest(in2).bStopped);
}

// 20261112 ZJH P1b I1：评估器认「分数最高的那个实例」的纯函数——第一个分数是 NaN 时不能一直压着、空穴（无效值）不参与、
// 位置与角度三列在这个下标上都可用才一起取（只有一两列可用就都不取，不让位置与角度来自不同的件）、最大 |角| 看所有有效实例。
// 20261112 ZJH P1c R3：最大 |角| 只统计分数不低于判定门限的实例——回测时查找门限压低了，门限以下的弱匹配（常是翻转 180° 的假匹配）也在列里，不能撑大自动角度范围
TEST_CASE("P1b pickEvalInstance: best valid score wins (NaN and empty cavities skipped, ties keep the earlier), pose only when row / col / angle are all usable, max |angle| over valid instances at or above the pass threshold") {
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    const QVariant vNone;   // 20261112 ZJH 无效值：穴位模式的空穴
    // 20261112 ZJH 第一个分数是 NaN：最高分仍是 0.9（下标 2），位置 / 角度取下标 2
    EvalInstancePick a = pickEvalInstance({dNaN, 0.8, 0.9}, {10.0, 20.0, 30.0}, {11.0, 21.0, 31.0}, {0.0, -170.0, 5.0}, 0.5);
    REQUIRE(a.nBest == 2);
    CHECK(a.dScore == doctest::Approx(0.9));
    // 20261112 ZJH 遗留修 4：显示取「产线下游取的那一件」= 列里第一个过门限的（下标 1，0.8 分），不是最高分那件
    CHECK(a.nShown == 1);
    CHECK(a.dShownScore == doctest::Approx(0.8));
    REQUIRE(a.bPose);
    CHECK(a.dRow == doctest::Approx(20.0));
    CHECK(a.dCol == doctest::Approx(21.0));
    CHECK(a.dAngleDeg == doctest::Approx(-170.0));
    CHECK(a.dMaxAbsAngleDeg == doctest::Approx(170.0));   // 20261112 ZJH 最大 |角| 与谁分数最高无关（0.8 的那个过门限）；NaN 分数的实例（下标 0）不算
    // 20261112 ZJH 空穴（无效值）不参与；同分取靠前
    EvalInstancePick b = pickEvalInstance({vNone, 0.7, 0.7}, {vNone, 5.0, 6.0}, {vNone, 7.0, 8.0}, {vNone, 1.0, 2.0}, 0.5);
    CHECK(b.nBest == 1);
    CHECK(b.dRow == doctest::Approx(5.0));
    // 20261112 ZJH 最高分那个实例的角度格是无效值：位置与角度都不取（不能位置取这一件、角度却是别的件的）
    EvalInstancePick c = pickEvalInstance({0.5, 0.9}, {1.0, 2.0}, {3.0, 4.0}, {QVariant(10.0), vNone}, 0.4);
    CHECK(c.nBest == 1);
    CHECK(c.nShown == 0);                                 // 20261112 ZJH 遗留修 4：门限 0.4 下第一个过门限的是下标 0，它三列都可用
    CHECK(c.bPose);
    CHECK(c.dAngleDeg == doctest::Approx(10.0));
    CHECK(c.dMaxAbsAngleDeg == doctest::Approx(10.0));    // 20261112 ZJH 门限 0.4：0.5 分的那个过门限，它的 |角| 照给
    // 20261112 ZJH 同样的数据、判定门限 0.7：0.5 分的实例不过门限，不算；另一个角度格无效——没有可统计的角
    EvalInstancePick c2 = pickEvalInstance({0.5, 0.9}, {1.0, 2.0}, {3.0, 4.0}, {QVariant(10.0), vNone}, 0.7);
    CHECK(std::isnan(c2.dMaxAbsAngleDeg));
    CHECK(c2.nShown == 1);                                // 20261112 ZJH 遗留修 4：门限 0.7 下第一个过门限的是下标 1；它的角度格无效：位置与角度都不取
    CHECK_FALSE(c2.bPose);
    // 20261112 ZJH 遗留修 4：没有一个过门限——退回最高分那件（照旧报「没找到」时的最高分）
    EvalInstancePick h = pickEvalInstance({0.3, 0.6}, {1.0, 2.0}, {3.0, 4.0}, {5.0, 6.0}, 0.7);
    CHECK(h.nBest == 1);
    CHECK(h.nShown == 1);
    CHECK(h.dShownScore == doctest::Approx(0.6));
    CHECK(h.dRow == doctest::Approx(2.0));
    // 20261112 ZJH 遗留修 4：按行排序的节点——列的次序就是产线的次序，第一件 0.75 分过门限 0.7，显示它（最高分 0.95 在后面）
    EvalInstancePick k = pickEvalInstance({0.75, 0.95}, {100.0, 300.0}, {50.0, 60.0}, {1.0, 2.0}, 0.7);
    CHECK(k.nBest == 1);
    CHECK(k.nShown == 0);
    CHECK(k.dShownScore == doctest::Approx(0.75));
    CHECK(k.dRow == doctest::Approx(100.0));
    // 20261112 ZJH 只有行列、没有角度列：同样都不取
    EvalInstancePick d = pickEvalInstance({0.5, 0.9}, {1.0, 2.0}, {3.0, 4.0}, {}, 0.5);
    CHECK(d.nBest == 1);
    CHECK_FALSE(d.bPose);
    CHECK(std::isnan(d.dMaxAbsAngleDeg));                  // 20261112 ZJH 没有有效角度：NaN（调用方退回显示用的那一个）
    // 20261112 ZJH 分数列里一个有效的都没有：没认出来
    EvalInstancePick e = pickEvalInstance({vNone, dNaN}, {1.0, 2.0}, {3.0, 4.0}, {0.0, 0.0}, 0.5);
    CHECK(e.nBest == -1);
    CHECK(std::isnan(e.dScore));
    CHECK_FALSE(e.bPose);
    CHECK(std::isnan(e.dMaxAbsAngleDeg));                  // 20261112 ZJH P1c R3：NaN / 空穴分数的实例角度不算（改前把它们的角度也算进去）
    // 20261112 ZJH 单实例：与节点标量一致（列长 1）
    EvalInstancePick f = pickEvalInstance({0.95}, {100.0}, {200.0}, {-3.5}, 0.5);
    CHECK(f.nBest == 0);
    CHECK(f.bPose);
    CHECK(f.dAngleDeg == doctest::Approx(-3.5));
    CHECK(f.dMaxAbsAngleDeg == doctest::Approx(3.5));
    // 20261112 ZJH P1c R3：低分实例的大角度不撑大范围——0.3 分的实例（假匹配）转了 170°，判定门限 0.7 下不算，范围只看 0.9 分那件的 2°
    EvalInstancePick g = pickEvalInstance({0.9, 0.3}, {1.0, 2.0}, {3.0, 4.0}, {2.0, 170.0}, 0.7);
    CHECK(g.nBest == 0);
    CHECK(g.dMaxAbsAngleDeg == doctest::Approx(2.0));
    // 20261112 ZJH 门限降到 0.2（等于把弱匹配也算进来）才是 170°：证明上一条确实是门限在起作用
    EvalInstancePick g2 = pickEvalInstance({0.9, 0.3}, {1.0, 2.0}, {3.0, 4.0}, {2.0, 170.0}, 0.2);
    CHECK(g2.dMaxAbsAngleDeg == doctest::Approx(170.0));
}
