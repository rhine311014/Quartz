// 20261106 ZJH 区域裁剪按线程定格（AlignSim 实测 11-06 实发）：HALCON 的 clip_region 把区域裁到**调用线程自己的**
// tsp_width / tsp_height。线程第一次碰 HALCON 时抄一份当时的全局值（缺省 128×128），之后只有本线程新建更大的图才会长——
// 工位线程在 onStarted 里设线程数就定格在 128，相机帧在采集线程建、单色图不转灰度不平滑，搜索框于是被裁成 (0,0)-(127,127)：
// searchMode=roi 一律找不到、整图能找到，叠加框按数值画、看着又是对的。
// 用例在新起的 std::thread 里先把本线程裁剪范围压回 128（复现工位线程的处境），图在主线程建，再看区域 / 算子结果。
// 用例名用英文前缀 RegionClip：Windows 上 -tc=中文 一例都匹配不到
#include <doctest/doctest.h>
#include "FlowEngine.h"
#include "Frame.h"
#include "HalconEngine.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QDir>
#include <QUuid>
#include <QVariantMap>
#include <HalconCpp.h>
#include <thread>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {

// 20261106 ZJH 搜索图幅：宽 900、高 600，两边都远大于 128
constexpr Hlong s_nImgW = 900;
constexpr Hlong s_nImgH = 600;
// 20261106 ZJH 零件在搜索图里的平移量（相对参考图）：整件落在 128 之外
constexpr double s_dOffRow = 300.0;
constexpr double s_dOffCol = 500.0;

// 20261106 ZJH 把本线程的区域裁剪范围压回缺省 128×128——工位线程第一次碰 HALCON 时就是这个值
void clampThreadClipTo128() {
    HSystem::SetSystem(HTuple("tsp_width"), HTuple(Hlong(128)));    // 20261106 ZJH 本线程的裁剪宽
    HSystem::SetSystem(HTuple("tsp_height"), HTuple(Hlong(128)));   // 20261106 ZJH 本线程的裁剪高
}

// 20261106 ZJH 在本线程生成整图那么大的矩形，交回它被裁后的右下角（行、列）
void fullRectCorner(Hlong* pRow2, Hlong* pCol2) {
    HRegion hoRect;                                                                         // 20261106 ZJH 整图矩形
    hoRect.GenRectangle1(0.0, 0.0, static_cast<double>(s_nImgH - 1), static_cast<double>(s_nImgW - 1));
    Hlong nR1 = 0, nC1 = 0;                                                                 // 20261106 ZJH 左上角（不用）
    hoRect.SmallestRectangle1(&nR1, &nC1, pRow2, pCol2);                                    // 20261106 ZJH 外接矩形右下角
}

// 20261106 ZJH 合成零件（与 TestShapeMatchMask 同一份）：200×200 暗底（30），中央 60×40 亮矩形 + 右上角亮圆打破旋转对称
HImage synthPart() {
    HImage img;
    img.GenImageConst("byte", 200, 200);
    img = img.ScaleImage(0.0, 30.0);
    HRegion rect; rect.GenRectangle1(80.0, 70.0, 119.0, 129.0);
    HRegion dot;  dot.GenCircle(70.0, 140.0, 8.0);
    img = img.PaintRegion(rect, 220.0, "fill");
    img = img.PaintRegion(dot, 220.0, "fill");
    return img;
}

// 20261106 ZJH 同一个零件平移到 (s_dOffRow, s_dOffCol) 画在 900×600 暗底上（单通道 byte：算子不转灰度，不会顺手撑大裁剪范围）
HImage bigScene() {
    HImage img;
    img.GenImageConst("byte", s_nImgW, s_nImgH);
    img = img.ScaleImage(0.0, 30.0);
    HRegion rect; rect.GenRectangle1(80.0 + s_dOffRow, 70.0 + s_dOffCol, 119.0 + s_dOffRow, 129.0 + s_dOffCol);
    HRegion dot;  dot.GenCircle(70.0 + s_dOffRow, 140.0 + s_dOffCol, 8.0);
    img = img.PaintRegion(rect, 220.0, "fill");
    img = img.PaintRegion(dot, 220.0, "fill");
    return img;
}

QVariantMap rect1(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }

FlowNode node(const QString& strName, const char* szType, const QVariantMap& mapParams) {
    FlowNode n;
    n.strName = strName;
    n.strType = QLatin1String(szType);
    for (auto it = mapParams.cbegin(); it != mapParams.cend(); ++it) n.params.set(it.key(), it.value());
    return n;
}

const NodeReport* reportOf(const RunReport& rep, const QString& strName) {
    for (const NodeReport& nr : rep.nodes) {
        if (nr.strName == strName) return &nr;
    }
    return nullptr;
}

}  // namespace

TEST_CASE("RegionClip ensureRegionClipFits: 定格 128 的线程撑到图幅后区域不再被裁；只增不减；没初始化的图不动不抛") {
    const HImage hoBig = bigScene();   // 20261106 ZJH 图在主线程建：只撑大主线程与全局，不撑新线程
    const HImage hoSmall = synthPart();   // 20261106 ZJH 小图（200×200）：撑过大图之后再撑小图，不许缩回去
    Hlong nRowBefore = -1, nColBefore = -1;   // 20261106 ZJH 撑之前：整图矩形被裁后的右下角
    Hlong nRowAfter = -1, nColAfter = -1;     // 20261106 ZJH 撑到大图之后
    Hlong nRowSmall = -1, nColSmall = -1;     // 20261106 ZJH 再拿小图撑一次之后
    bool bThrew = false;                      // 20261106 ZJH 线程里有没有抛（doctest 断言不能在别的线程里写）
    std::thread th([&] {
        try {
            clampThreadClipTo128();                                       // 20261106 ZJH 复现工位线程的处境
            fullRectCorner(&nRowBefore, &nColBefore);                     // 20261106 ZJH 前提：此刻真的被裁
            HalconEngine::ensureRegionClipFits(HImage());                 // 20261106 ZJH 没初始化的图：什么都不做
            HalconEngine::ensureRegionClipFits(hoBig);                    // 20261106 ZJH 撑到 900×600
            fullRectCorner(&nRowAfter, &nColAfter);
            HalconEngine::ensureRegionClipFits(hoSmall);                  // 20261106 ZJH 小图：不缩
            fullRectCorner(&nRowSmall, &nColSmall);
        } catch (...) {
            bThrew = true;
        }
    });
    th.join();
    CHECK_FALSE(bThrew);
    // 20261106 ZJH 前提（不成立说明 HALCON 换了裁剪语义，下面的结论都不作数）
    CHECK(nRowBefore == 127);
    CHECK(nColBefore == 127);
    CHECK(nRowAfter == s_nImgH - 1);
    CHECK(nColAfter == s_nImgW - 1);
    CHECK(nRowSmall == s_nImgH - 1);
    CHECK(nColSmall == s_nImgW - 1);
}

TEST_CASE("RegionClip FlowEngine: 工位线程裁剪定格 128、帧在别的线程建——形状匹配 / 灰度匹配搜索区与斑点区域在 128 外照样找到") {
    ToolRegistry registry;
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_clip_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(strDir);
    struct DirGuard { QString strDir; ~DirGuard() { QDir(strDir).removeRecursively(); } } guard{strDir};
    const QString strRef = strDir + QStringLiteral("/ref.png");
    synthPart().WriteImage("png", 0, strRef.toStdString().c_str());
    // 20261106 ZJH 三个节点并排、都读「图像源.image」：搜索区 / 区域都框住平移后的零件，整块在 128 之外
    const QVariantMap mapSearch = rect1(s_dOffRow, s_dOffCol - 50.0, s_dOffRow + 200.0, s_dOffCol + 250.0);
    Flow flow;
    flow.nodes = {
        node(QStringLiteral("形状匹配"), "ShapeMatch", {{"refImage", strRef}, {"modelRoi", rect1(60, 60, 140, 160)}, {"trainRequest", 1}, {"minScore", 0.5},
                                                     {"searchMode", QStringLiteral("roi")}, {"searchRoi", mapSearch}}),
        node(QStringLiteral("灰度匹配"), "NccMatch", {{"refImage", strRef}, {"modelFile", strDir + QStringLiteral("/ncc.ncm")}, {"modelRoi", rect1(60, 60, 140, 160)},
                                                   {"trainRequest", 1}, {"searchMode", QStringLiteral("roi")}, {"searchRoi", mapSearch}}),
        node(QStringLiteral("斑点"), "Blob", {{"shape", QStringLiteral("rect1")}, {"roiRect1", mapSearch}, {"segMode", QStringLiteral("fixed")},
                                            {"grayMin", 128.0}, {"grayMax", 255.0}}),
    };
    FlowInstance inst;
    QString strErr;
    REQUIRE_MESSAGE(FlowEngine::instantiate(flow, registry, inst, &strErr), strErr.toStdString());   // 20261106 ZJH 训练在主线程
    const HImage hoScene = bigScene();   // 20261106 ZJH 帧在主线程建（现场是采集线程）
    ResultTable table;
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), hoScene);
    RunReport rep;
    bool bThrew = false;
    std::thread th([&] {
        try {
            clampThreadClipTo128();                          // 20261106 ZJH 工位线程：第一次碰 HALCON 就定格 128
            auto pFrame = std::make_shared<Frame>();
            pFrame->hoImage = hoScene;                       // 20261106 ZJH 帧带着相机图（现场图像源节点从这里取）
            RunContext rc;
            rc.frame = pFrame;
            rc.pTable = &table;
            rep = FlowEngine::run(inst, rc);
        } catch (...) {
            bThrew = true;
        }
    });
    th.join();
    REQUIRE_FALSE(bThrew);
    for (const char* sz : {"形状匹配", "灰度匹配", "斑点"}) {
        const NodeReport* p = reportOf(rep, QString::fromUtf8(sz));
        REQUIRE(p);
        CHECK_MESSAGE(p->status == ToolStatus::Ok, sz, " ", p->strErr.toStdString());
    }
    // 20261106 ZJH 形状匹配：原点 = 训练框重心 (100,110)，平移后 (400,610)
    REQUIRE(table.hasScalar(QStringLiteral("形状匹配.found")));
    CHECK(table.scalar(QStringLiteral("形状匹配.found"))[0].toBool());
    CHECK(table.scalar(QStringLiteral("形状匹配.row"))[0].toDouble() == doctest::Approx(100.0 + s_dOffRow).epsilon(0.005));
    CHECK(table.scalar(QStringLiteral("形状匹配.col"))[0].toDouble() == doctest::Approx(110.0 + s_dOffCol).epsilon(0.005));
    // 20261106 ZJH 灰度匹配：找到即可（原点口径另有用例钉）
    REQUIRE(table.hasScalar(QStringLiteral("灰度匹配.found")));
    CHECK(table.scalar(QStringLiteral("灰度匹配.found"))[0].toBool());
    // 20261106 ZJH 斑点：亮矩形 40×60 = 2400 加亮圆约 200，两块
    REQUIRE(table.hasScalar(QStringLiteral("斑点.count")));
    CHECK(table.scalar(QStringLiteral("斑点.count"))[0].toInt() == 2);
    CHECK(table.scalar(QStringLiteral("斑点.areaSum"))[0].toDouble() > 2500.0);
}
