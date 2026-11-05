// 20261012 ZJH Q5-T7 装配向导「一键调优」的核心（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §4、裁定 Q5-R8）。
//
// 为什么非测不可：
//   · 一键调优直接改方案里的工具参数：调错工位（别的装配工位的、停用的）、没图也去调，都会把现场调好的值改坏；
//   · 写参走 Solution::setParams（整批校验、审计、热更新）——绕开它写进去的值工位那边整份拒收、界面看不出来；
//   · 汇总要点名没图的工位，否则用户以为全调过了。
#include <doctest/doctest.h>

#include "AsmAutoTune.h"   // 被测
#include "AsmSlots.h"      // 20261012 ZJH Q5 评审：recordStationName（记录工位）
#include "AsmTuneJob.h"    // 20261012 ZJH Q5 评审 A-4：被测——一键调优的作业（真执行器）
#include "BaseTransform.h"  // 20261012 ZJH Q5 评审 A-5：试跑记下的输入基准（位姿六元组）
#include "AsmCreate.h"     // createAssemblyStation / defaultAssemblyDef
#include "AsmTrunk.h"      // positionStationName
#include "AssemblyDef.h"
#include "PluginHost.h"    // 装真插件（写参校验按插件规格）
#include "Solution.h"
#include "ToolRegistry.h"

#include <HalconCpp.h>
#include <QCoreApplication>
#include <QElapsedTimer>   // 20261012 ZJH Q5 评审：等作业跑完
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <vector>

using namespace quartz::assembly;
using quartz::vision::FlowEdge;   // 20261012 ZJH Q5 评审
using quartz::vision::FlowNode;
using quartz::vision::Solution;

namespace {

// 20261012 ZJH 200 × 200：亮底 220、暗条 [80, 120]（40），2 px 斜坡
HalconCpp::HImage barImage() {
    constexpr int nW = 200, nH = 200;
    auto fnStep = [](double dX, double dX0) { return std::clamp((dX - dX0) / 2.0 + 0.5, 0.0, 1.0); };
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(nW) * nH);
    for (int c = 0; c < nW; ++c) {
        const double dV = 220.0 - 180.0 * (fnStep(c, 80.0) - fnStep(c, 120.0));
        for (int r = 0; r < nH; ++r) vecBuf[static_cast<std::size_t>(r) * nW + c] = static_cast<unsigned char>(std::lround(dV));
    }
    return HalconCpp::HImage("byte", nW, nH, vecBuf.data());
}

// 20261012 ZJH Q5 评审 A-4：200 × 200 平场 220（相机原帧上「没有边」的那张）
HalconCpp::HImage flatImage() {
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(200) * 200, 220);
    return HalconCpp::HImage("byte", 200, 200, vecBuf.data());
}

// 20261012 ZJH 一把横跨暗条的卡尺（边对、阈值 dThr）
FlowNode caliper(const QString& strName, double dThr, bool bEnabled) {
    FlowNode n;
    n.strName = strName;
    n.strType = QStringLiteral("Caliper");
    n.bEnabled = bEnabled;
    n.params.set(QStringLiteral("mode"), QStringLiteral("pairs"));
    n.params.set(QStringLiteral("measureRoi"), QVariantMap{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 100.0}, {QStringLiteral("phi"), 0.0},
                                                          {QStringLiteral("len1"), 30.0}, {QStringLiteral("len2"), 5.0}});
    n.params.set(QStringLiteral("threshold"), dThr);
    return n;
}

// 20261012 ZJH Q5 评审：装真插件、建好装配工位「装配1」（目标1、对象1 两个位置工位）的方案（各用例共用）
struct TuneRig {
    quartz::vision::ToolRegistry registry;                         // 20261012 ZJH 真插件（写参校验按插件规格）
    Solution sol = Solution::makeEmpty(QStringLiteral("调优用例"));   // 20261012 ZJH 内存方案
    QString strT;                                                  // 20261012 ZJH 目标1 的位置工位
    QString strO;                                                  // 20261012 ZJH 对象1 的位置工位
    bool setUp() {
        quartz::vision::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
        if (!registry.has(QStringLiteral("Caliper")) || !registry.has(QStringLiteral("ShapeMatch"))) return false;   // 20261102 ZJH 第 3 刀：Mark 是形状匹配
        sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
        AsmTableChange chg;
        QString strErr;
        if (!createAssemblyStation(&sol, QStringLiteral("装配1"), defaultAssemblyDef({QStringLiteral("相机1")}, {}), &chg, &strErr)) return false;
        strT = positionStationName(QStringLiteral("装配1"), QStringLiteral("目标1"));
        strO = positionStationName(QStringLiteral("装配1"), QStringLiteral("对象1"));
        return sol.station(strT) != nullptr && sol.station(strO) != nullptr;   // 20261012 ZJH 两个位置工位都在
    }
    // 20261012 ZJH 某工具的阈值（方案里）
    double threshold(const QString& strSt, const QString& strNode) const {
        const quartz::vision::StationDef* p = sol.station(strSt);
        const FlowNode* n = p ? p->flow.node(strNode) : nullptr;
        return n ? n->params.value(QStringLiteral("threshold")).toDouble() : -1.0;
    }
};

// 20261012 ZJH Q5 评审：跑成了的一轮——这些图都在表里
AsmTuneRun okRun(const QHash<QString, HalconCpp::HImage>& images) {
    AsmTuneRun run;
    run.bOk = true;
    run.images = images;
    return run;
}

}   // namespace

TEST_CASE("Q5-T7 一键调优核心：装配工位名下启用的卡尺按各工位最近一帧调——偏高的阈值调下来写进方案、没图的工位跳过并点名、停用的不动、再调一次已合适不写；不是装配工位什么都不列") {
    quartz::vision::ToolRegistry registry;
    quartz::vision::PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    REQUIRE(registry.has(QStringLiteral("Caliper")));
    Solution sol = Solution::makeEmpty(QStringLiteral("调优用例"));
    sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(createAssemblyStation(&sol, QStringLiteral("装配1"), defaultAssemblyDef({QStringLiteral("相机1")}, {}), &chg, &strErr), strErr.toStdString());
    const QString strT = positionStationName(QStringLiteral("装配1"), QStringLiteral("目标1"));
    const QString strO = positionStationName(QStringLiteral("装配1"), QStringLiteral("对象1"));
    REQUIRE(sol.station(strT) != nullptr);
    REQUIRE(sol.station(strO) != nullptr);
    // 20261012 ZJH 目标1：一把启用、一把停用；对象1：一把启用
    sol.station(strT)->flow.nodes << caliper(QStringLiteral("卡尺1"), 250.0, true) << caliper(QStringLiteral("卡尺2"), 250.0, false);
    sol.station(strO)->flow.nodes << caliper(QStringLiteral("卡尺3"), 250.0, true);
    // 20261021 ZJH Q16b 评审 B-7b：斑点能取样但没有一键调优（取舍 B-c）——启用的斑点不进调优清单
    FlowNode blob;
    blob.strName = QStringLiteral("斑点1");
    blob.strType = QStringLiteral("Blob");
    blob.bEnabled = true;
    sol.station(strO)->flow.nodes << blob;
    // 20261012 ZJH ① 列出能调的：按位置表顺序、停用的不算；位置工位自己不是装配工位
    const QVector<AsmTuneTarget> vecT = asmTuneTargets(sol, QStringLiteral("装配1"));
    REQUIRE(vecT.size() == 2);
    CHECK(vecT[0].strStation == strT);
    CHECK(vecT[0].strNode == QStringLiteral("卡尺1"));
    CHECK(vecT[1].strStation == strO);
    CHECK(vecT[1].strNode == QStringLiteral("卡尺3"));
    CHECK(asmTuneTargets(sol, strT).isEmpty());
    CHECK(asmTuneTargets(sol, QStringLiteral("没有这个工位")).isEmpty());
    // 20261012 ZJH ② 目标1 有图、对象1 没图（Q5 评审 A-4：调用方给的是「按最近一帧试跑一轮」的结果——卡尺读的「图像源.image」在表里）
    const HalconCpp::HImage img = barImage();
    int nAsked = 0;   // 20261012 ZJH 试跑次数（每个工位只跑一次）
    auto fnRun = [&](const QString& strSt) {
        ++nAsked;
        if (strSt != strT) {   // 20261012 ZJH 对象1：没拍过
            AsmTuneRun run;
            run.strWhy = QStringLiteral("没有图，先拍一次");
            return run;
        }
        return okRun({{QStringLiteral("图像源.image"), img}});
    };
    const AsmAutoTuneReport r = asmAutoTune(&sol, registry, QStringLiteral("装配1"), fnRun);
    CHECK(nAsked == 2);
    CHECK(r.nTuned == 1);
    CHECK(r.nSkipped == 1);
    CHECK(r.nFailed == 0);
    const double dThr = sol.station(strT)->flow.node(QStringLiteral("卡尺1"))->params.value(QStringLiteral("threshold")).toDouble();
    CHECK(dThr < 250.0);
    CHECK(dThr >= 1.0);
    CHECK(sol.station(strT)->flow.node(QStringLiteral("卡尺2"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(250.0));   // 20261012 ZJH 停用的不动
    CHECK(sol.station(strO)->flow.node(QStringLiteral("卡尺3"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(250.0));   // 20261012 ZJH 没图的不动
    const QString strLines = r.lstLines.join(QLatin1Char('\n'));
    INFO(strLines.toStdString());
    CHECK(strLines.contains(QStringLiteral("卡尺1")));
    CHECK(strLines.contains(QStringLiteral("阈值")));
    CHECK(strLines.contains(strO));
    CHECK(strLines.contains(QStringLiteral("先拍一次")));
    CHECK(asmAutoTuneSummary(r).contains(QStringLiteral("调了 1 个")));
    CHECK(asmAutoTuneSummary(r).contains(QStringLiteral("跳过 1 个")));
    REQUIRE(r.vecWritten.size() == 1);   // 20261012 ZJH Q5 评审 B-7：写了谁（组合根据此刷新编辑器）
    CHECK(r.vecWritten[0].strNode == QStringLiteral("卡尺1"));
    // 20261012 ZJH ③ 再调一次：已是合适的值，不写
    const AsmAutoTuneReport r2 = asmAutoTune(&sol, registry, QStringLiteral("装配1"), fnRun);
    CHECK(r2.nTuned == 0);
    CHECK(r2.nUnchanged == 1);
    CHECK(sol.station(strT)->flow.node(QStringLiteral("卡尺1"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(dThr));
}

TEST_CASE("Q5R-A4 一键调优用工具真读的那张图：读预处理输出的按那张调（相机原帧是平场），读的图这一轮没有就点名不调") {
    TuneRig rig;
    REQUIRE(rig.setUp());
    FlowNode cPre = caliper(QStringLiteral("卡尺1"), 250.0, true);   // 20261012 ZJH 读预处理输出
    cPre.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    FlowNode cMiss = caliper(QStringLiteral("卡尺2"), 250.0, true);  // 20261012 ZJH 读一张这一轮没有的图
    cMiss.params.set(QStringLiteral("imageFrom"), QStringLiteral("缺的.image"));
    rig.sol.station(rig.strT)->flow.nodes << cPre << cMiss;
    const AsmAutoTuneReport r = asmAutoTune(&rig.sol, rig.registry, QStringLiteral("装配1"), [](const QString&) {
        return okRun({{QStringLiteral("图像源.image"), flatImage()}, {QStringLiteral("预处理.image"), barImage()}});
    });
    const QString strLines = r.lstLines.join(QLatin1Char('\n'));
    INFO(strLines.toStdString());
    CHECK(r.nTuned == 1);
    CHECK(r.nFailed == 1);
    CHECK(rig.threshold(rig.strT, QStringLiteral("卡尺1")) < 250.0);                              // 20261012 ZJH 按预处理那张调下来了
    CHECK(rig.threshold(rig.strT, QStringLiteral("卡尺2")) == doctest::Approx(250.0));            // 20261012 ZJH 没图的不动
    CHECK(strLines.contains(QStringLiteral("缺的.image")));
}

TEST_CASE("Q5R-A5 一键调优跟着定位基准走：框先换到这一帧再量（零件右挪 30 列也调得对）；这一轮没有它的基准 / 坏位姿跳过并点名定位；定位停用就不要基准") {
    TuneRig rig;
    REQUIRE(rig.setUp());
    quartz::vision::StationDef* pT = rig.sol.station(rig.strT);
    REQUIRE(pT->flow.node(QStringLiteral("Mark")) != nullptr);   // 20261012 ZJH 主干里的定位（粗定位，发基准）
    FlowNode cBase = caliper(QStringLiteral("卡尺5"), 250.0, true);
    // 20261012 ZJH 参考系里的框：暗条在参考位姿下是 [50, 90]、框中心 70；这一帧零件右挪了 30 列（暗条在 [80, 120]）
    cBase.params.set(QStringLiteral("measureRoi"), QVariantMap{{QStringLiteral("row"), 100.0}, {QStringLiteral("col"), 70.0}, {QStringLiteral("phi"), 0.0},
                                                              {QStringLiteral("len1"), 30.0}, {QStringLiteral("len2"), 5.0}});
    pT->flow.nodes << cBase;
    pT->flow.edges << FlowEdge{QStringLiteral("Mark"), QStringLiteral("卡尺5")};   // 20261012 ZJH 接在定位后面（首前驱 = Mark）
    HalconCpp::HHomMat2D hom;
    hom.HomMat2dIdentity();
    hom = hom.HomMat2dTranslate(0.0, 30.0);   // 20261012 ZJH 参考系 → 这一帧：列挪 30
    auto fnRunWith = [](const QVariantList& lstBase) {
        return [lstBase](const QString&) {
            AsmTuneRun run = okRun({{QStringLiteral("图像源.image"), barImage()}});
            if (!lstBase.isEmpty()) run.inputBases.insert(QStringLiteral("卡尺5"), lstBase);
            return run;
        };
    };
    // 20261012 ZJH ① 有这一帧的基准：框换到 100 列再量，调下来（不换就量在 70 列，框里只有一条边）
    const AsmAutoTuneReport r1 = asmAutoTune(&rig.sol, rig.registry, QStringLiteral("装配1"), fnRunWith(quartz::abi::homToTuple(hom)));
    INFO(r1.lstLines.join(QLatin1Char('\n')).toStdString());
    CHECK(r1.nTuned == 1);
    CHECK(rig.threshold(rig.strT, QStringLiteral("卡尺5")) < 250.0);
    // 20261012 ZJH ② 这一轮没记它的基准（定位没找到 / 没跑到它）：跳过、点名定位、不动
    pT->flow.node(QStringLiteral("卡尺5"))->params.set(QStringLiteral("threshold"), 250.0);
    const AsmAutoTuneReport r2 = asmAutoTune(&rig.sol, rig.registry, QStringLiteral("装配1"), fnRunWith(QVariantList()));
    const QString strLines2 = r2.lstLines.join(QLatin1Char('\n'));
    INFO(strLines2.toStdString());
    CHECK(r2.nTuned == 0);
    CHECK(r2.nSkipped == 1);
    CHECK(strLines2.contains(QStringLiteral("Mark")));
    CHECK(strLines2.contains(QStringLiteral("基准")));
    CHECK(rig.threshold(rig.strT, QStringLiteral("卡尺5")) == doctest::Approx(250.0));
    // 20261012 ZJH ③ 坏位姿（六个 NaN）同样跳过
    const AsmAutoTuneReport r3 = asmAutoTune(&rig.sol, rig.registry, QStringLiteral("装配1"), fnRunWith(quartz::abi::nanHomTuple()));
    CHECK(r3.nSkipped == 1);
    CHECK(rig.threshold(rig.strT, QStringLiteral("卡尺5")) == doctest::Approx(250.0));
    // 20261012 ZJH ④ 定位停用（只接力、不发基准）：框就是这一帧的坐标，不要基准——框挪到暗条上（100 列），没记基准照样调
    pT->flow.node(QStringLiteral("Mark"))->bEnabled = false;
    QVariantMap roiHere = pT->flow.node(QStringLiteral("卡尺5"))->params.value(QStringLiteral("measureRoi")).toMap();
    roiHere.insert(QStringLiteral("col"), 100.0);
    pT->flow.node(QStringLiteral("卡尺5"))->params.set(QStringLiteral("measureRoi"), roiHere);
    const AsmAutoTuneReport r4 = asmAutoTune(&rig.sol, rig.registry, QStringLiteral("装配1"), fnRunWith(QVariantList()));
    INFO(r4.lstLines.join(QLatin1Char('\n')).toStdString());
    CHECK(r4.nTuned == 1);
    CHECK(rig.threshold(rig.strT, QStringLiteral("卡尺5")) < 250.0);
}

TEST_CASE("Q5R-A11 一键调优：记录工位也调、每个工位只试跑一次；预检被拒的点名原因（单边找位配「最强」档极性）") {
    TuneRig rig;
    REQUIRE(rig.setUp());
    rig.sol.station(rig.strT)->flow.nodes << caliper(QStringLiteral("卡尺1"), 250.0, true) << caliper(QStringLiteral("卡尺2"), 250.0, true);
    FlowNode cPos = caliper(QStringLiteral("卡尺3"), 250.0, true);   // 20261012 ZJH 单边找位 + 「最强」档：调得出，预检不收
    cPos.params.set(QStringLiteral("mode"), QStringLiteral("pos"));
    cPos.params.set(QStringLiteral("transition"), QStringLiteral("negative_strongest"));
    rig.sol.station(rig.strO)->flow.nodes << cPos;
    quartz::vision::StationDef rec;   // 20261012 ZJH 目标1 的记录工位（只记录的卡槽在这里）
    rec.strName = recordStationName(QStringLiteral("装配1"), QStringLiteral("目标1"));
    rec.flow.nodes << caliper(QStringLiteral("卡尺4"), 250.0, true);
    rig.sol.stations.push_back(rec);
    // 20261012 ZJH 涉及的工位：按位置表——目标1 的位置工位、它的记录工位、对象1 的位置工位
    CHECK(asmTuneStations(rig.sol, QStringLiteral("装配1")) == QStringList{rig.strT, rec.strName, rig.strO});
    QHash<QString, int> mapAsked;   // 20261012 ZJH 每个工位试跑了几次
    const AsmAutoTuneReport r = asmAutoTune(&rig.sol, rig.registry, QStringLiteral("装配1"), [&mapAsked](const QString& strSt) {
        mapAsked[strSt] += 1;
        return okRun({{QStringLiteral("图像源.image"), barImage()}});
    });
    const QString strLines = r.lstLines.join(QLatin1Char('\n'));
    INFO(strLines.toStdString());
    CHECK(mapAsked.size() == 3);
    for (auto it = mapAsked.cbegin(); it != mapAsked.cend(); ++it) CHECK(it.value() == 1);   // 20261012 ZJH 一个工位只跑一次（目标1 有两把卡尺）
    CHECK(r.nTuned == 3);
    CHECK(rig.threshold(rec.strName, QStringLiteral("卡尺4")) < 250.0);   // 20261012 ZJH 记录工位的也调了
    CHECK(r.nFailed == 1);
    CHECK(strLines.contains(QStringLiteral("卡尺3")));
    CHECK(strLines.contains(QStringLiteral("没写进")));
    CHECK(rig.threshold(rig.strO, QStringLiteral("卡尺3")) == doctest::Approx(250.0));   // 20261012 ZJH 预检不收：一个字不写
}

TEST_CASE("Q5R-A4 一键调优作业：各工位按最近一帧在执行器的工作线程上真跑一轮再调（写方案、交回写了谁）；没帧的跳过；跑的期间再发被拒、不在发起时同步交回") {
    TuneRig rig;
    REQUIRE(rig.setUp());
    // 20261012 ZJH 目标1 的位置工位换成最小流程：图像源 → 卡尺1（读图像源输出；没有定位）
    quartz::vision::StationDef* pT = rig.sol.station(rig.strT);
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    // 20261012 ZJH 方案里是单张图片来源、图片不存在：作业要把它改成相机来源，喂的就是最近那一帧（照原样跑会去盘上读、读不到）
    src.params.set(QStringLiteral("source"), QStringLiteral("file"));
    src.params.set(QStringLiteral("imageFile"), QStringLiteral("Z:/不存在/没有这张.png"));
    pT->flow.nodes = {src, caliper(QStringLiteral("卡尺1"), 250.0, true)};
    pT->flow.edges = {FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺1")}};
    rig.sol.station(rig.strO)->flow.nodes << caliper(QStringLiteral("卡尺2"), 250.0, true);   // 20261012 ZJH 对象1：没帧 → 跳过
    auto pFrame = std::make_shared<quartz::abi::Frame>();   // 20261012 ZJH 目标1 最近一帧
    pFrame->hoImage = barImage();
    const QString strT = rig.strT;
    quartz::ui::AsmTuneJob job(rig.sol, rig.registry, [pFrame, strT](const QString& strSt) {
        return strSt == strT ? quartz::abi::FramePtr(pFrame) : quartz::abi::FramePtr();
    });
    bool bDone = false;          // 20261012 ZJH 交回了
    AsmAutoTuneReport rep;       // 20261012 ZJH 交回的汇总
    QString strErr;
    REQUIRE_MESSAGE(job.start(QStringLiteral("装配1"), [&](const AsmAutoTuneReport& r) { rep = r; bDone = true; }, &strErr), strErr.toStdString());
    CHECK_FALSE(bDone);   // 20261012 ZJH 不在发起时同步交回
    CHECK(job.busy());
    CHECK_FALSE(job.start(QStringLiteral("装配1"), {}, &strErr));   // 20261012 ZJH 跑的期间再发被拒
    QElapsedTimer t;
    t.start();
    while (!bDone && t.elapsed() < 30000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    REQUIRE(bDone);
    CHECK_FALSE(job.busy());
    const QString strLines = rep.lstLines.join(QLatin1Char('\n'));
    INFO(strLines.toStdString());
    CHECK(rep.nTuned == 1);
    CHECK(rep.nSkipped == 1);
    REQUIRE(rep.vecWritten.size() == 1);
    CHECK(rep.vecWritten[0].strNode == QStringLiteral("卡尺1"));
    CHECK(rig.threshold(rig.strT, QStringLiteral("卡尺1")) < 250.0);
    CHECK(rig.threshold(rig.strO, QStringLiteral("卡尺2")) == doctest::Approx(250.0));
    CHECK(strLines.contains(rig.strO));
    CHECK(strLines.contains(QStringLiteral("先拍一次")));
    // 20261012 ZJH ② 全都没帧：照样在之后的事件循环里交回（不在发起时同步交回——调用方发起成功之后才摆忙态，先收到结果就乱了）
    quartz::ui::AsmTuneJob jobNone(rig.sol, rig.registry, [](const QString&) { return quartz::abi::FramePtr(); });
    bool bDoneNone = false;        // 20261012 ZJH 交回了
    AsmAutoTuneReport repNone;     // 20261012 ZJH 交回的汇总
    REQUIRE(jobNone.start(QStringLiteral("装配1"), [&](const AsmAutoTuneReport& r) { repNone = r; bDoneNone = true; }, &strErr));
    CHECK_FALSE(bDoneNone);
    t.restart();
    while (!bDoneNone && t.elapsed() < 10000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    REQUIRE(bDoneNone);
    CHECK(repNone.nTuned == 0);
    CHECK(repNone.nSkipped == 2);
}

TEST_CASE("Q9b-T2 一键调优不列标定点的位置工位：标定点只在标定走位时拍（最近一帧是走位时的图）") {
    Solution sol = Solution::makeEmpty(QStringLiteral("调优用例"));
    sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
    AssemblyDef def = defaultAssemblyDef({QStringLiteral("相机1")}, {});
    AsmPosition c = def.vecPositions.at(1);   // 20261012 ZJH 相机1 的标定点
    c.strName = QStringLiteral("标定1");
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    c.strStation.clear();                     // 20261012 ZJH 位置工位按名字起
    def.vecPositions.push_back(c);
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(createAssemblyStation(&sol, QStringLiteral("装配1"), def, &chg, &strErr), strErr.toStdString());
    const QString strC = positionStationName(QStringLiteral("装配1"), QStringLiteral("标定1"));
    const QString strT = positionStationName(QStringLiteral("装配1"), QStringLiteral("目标1"));
    REQUIRE(sol.station(strC) != nullptr);
    REQUIRE(sol.station(strT) != nullptr);
    sol.station(strC)->flow.nodes << caliper(QStringLiteral("卡尺9"), 250.0, true);
    sol.station(strT)->flow.nodes << caliper(QStringLiteral("卡尺1"), 250.0, true);
    const QVector<AsmTuneTarget> vecT = asmTuneTargets(sol, QStringLiteral("装配1"));
    REQUIRE(vecT.size() == 1);
    CHECK(vecT[0].strNode == QStringLiteral("卡尺1"));
}
