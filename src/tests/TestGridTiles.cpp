// 20261026 ZJH P2-e2（设计 docs/superpowers/specs/2026-10-26-quartz-p2e-production-design.md 裁定 P2e-6）：生产网格的格子规划——
// 多相机检测工位每台相机一格（第一格键 = 工位名、画主帧；第二台起键「工位 · 相机」），一条记录拆给几格（各画各的帧、只叠读那台的节点的图元）
#include "GridTiles.h"
#include "DisplayPack.h"
#include "PluginHost.h"
#include "Solution.h"
#include "Station.h"
#include "ToolRegistry.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QJsonObject>
#include <memory>

using namespace quartz;
using namespace quartz::ui;

namespace {

// 20261026 ZJH 真插件的注册表（imageCamerasOf 要按规格问上游出不出图，同 TestImageBinding）
vision::ToolRegistry& reg() {
    static vision::ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        vision::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}

// 20261026 ZJH 一个工位
vision::StationDef mkStation(const QString& strName, const QStringList& lstCams) {
    vision::StationDef st;
    st.strName = strName;
    st.lstCameras = lstCams;
    return st;
}

// 20261026 ZJH 一个节点
vision::FlowNode mkNode(const QString& strName, const QString& strType) {
    vision::FlowNode n;
    n.strName = strName;
    n.strType = strType;
    return n;
}

// 20261026 ZJH 一帧（只要相机名：拆记录不看像素）
abi::FramePtr mkFrame(const QString& strCamera) {
    auto pF = std::make_shared<abi::Frame>();
    pF->strCamera = strCamera;
    return pF;
}

// 20261026 ZJH 一条图元
abi::OverlayItem mkOverlay(const QString& strNode) {
    abi::OverlayItem item;
    item.strNode = strNode;
    return item;
}

// 20261026 ZJH 一格里留下的图元是哪几个节点的
QStringList overlayNodes(const RecordView& v) {
    QStringList lst;
    if (!v.pDisplay) return lst;
    for (const abi::OverlayItem& item : v.pDisplay->overlays) lst << item.strNode;
    return lst;
}

}   // namespace

TEST_CASE("P2-e2 planGridTiles: a single-camera station is one tile keyed by its name; a multi-camera station gets one tile per camera (first keyed by the station with the camera in the header, others keyed station · camera) next to each other; blank and duplicate cameras count once; capture-step, file-source, slave, assembly and record stations follow the old rules") {
    vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("网格"));
    sol.stations.push_back(mkStation(QStringLiteral("单"), {QStringLiteral("CamA")}));                                                    // 20261026 ZJH 单相机
    sol.stations.push_back(mkStation(QStringLiteral("多"), {QStringLiteral("CamB"), QString(), QStringLiteral("CamC"), QStringLiteral("CamB"), QStringLiteral("CamD")}));   // 20261026 ZJH 三台（空、重名各算一次）
    vision::StationDef stSlave = mkStation(QStringLiteral("从机的"), {QStringLiteral("CamE"), QStringLiteral("CamF")});   // 20261026 ZJH 从机执行：本机不画
    stSlave.strExecutor = QStringLiteral("slave:B");
    sol.stations.push_back(stSlave);
    vision::StationDef stAsm = mkStation(QStringLiteral("装配"), {});   // 20261026 ZJH 装配工位：节拍帧，不占格
    stAsm.extra.insert(QLatin1String(vision::kAssemblyKey), QJsonObject());
    sol.stations.push_back(stAsm);
    vision::StationDef stRec = mkStation(QStringLiteral("装配·目标1·记录"), {QStringLiteral("CamG")});   // 20261026 ZJH 记录工位：同相机的重复图，不占格
    stRec.extra.insert(QStringLiteral("assemblyRecordOwner"), QStringLiteral("装配"));
    sol.stations.push_back(stRec);
    vision::StationDef stFile = mkStation(QStringLiteral("文件"), {QStringLiteral("CamH"), QStringLiteral("CamI")});   // 20261026 ZJH 文件来源：没有相机可拆，一格
    vision::FlowNode nSrc = mkNode(QStringLiteral("图像源"), QStringLiteral("ImageSource"));
    nSrc.params.set(QStringLiteral("source"), QStringLiteral("file"));
    stFile.flow.nodes << nSrc;
    sol.stations.push_back(stFile);
    vision::StationDef stSteps = mkStation(QStringLiteral("多帧"), {QStringLiteral("CamJ"), QStringLiteral("CamK")});   // 20261026 ZJH 多帧采集：只拍第一台，一格
    stSteps.vecCaptureSteps.resize(2);
    sol.stations.push_back(stSteps);

    const QVector<GridTile> vec = planGridTiles(sol, [](const vision::StationDef& st) { return QStringLiteral("T(") + st.strName + QStringLiteral(")"); });
    REQUIRE(vec.size() == 6);
    CHECK(vec.at(0) == (GridTile{QStringLiteral("单"), QStringLiteral("单"), QString(), QStringLiteral("T(单)")}));
    CHECK(vec.at(1) == (GridTile{QStringLiteral("多"), QStringLiteral("多"), QString(), QStringLiteral("CamB · T(多)")}));   // 20261026 ZJH 第一格：键 = 工位名、标题写相机
    CHECK(vec.at(2) == (GridTile{QStringLiteral("多 · CamC"), QStringLiteral("多"), QStringLiteral("CamC"), QStringLiteral("T(多)")}));
    CHECK(vec.at(3) == (GridTile{QStringLiteral("多 · CamD"), QStringLiteral("多"), QStringLiteral("CamD"), QStringLiteral("T(多)")}));
    CHECK(vec.at(4) == (GridTile{QStringLiteral("文件"), QStringLiteral("文件"), QString(), QStringLiteral("T(文件)")}));
    CHECK(vec.at(5) == (GridTile{QStringLiteral("多帧"), QStringLiteral("多帧"), QString(), QStringLiteral("T(多帧)")}));
    CHECK(planGridTiles(vision::Solution::makeEmpty(QStringLiteral("空")), {}).isEmpty());   // 20261026 ZJH 空方案：没有格
    // 20261026 ZJH 没给触发文字：标题只剩相机（不崩）
    const QVector<GridTile> vecNoTrig = planGridTiles(sol, {});
    REQUIRE(vecNoTrig.size() == 6);
    CHECK(vecNoTrig.at(0).strHeader.isEmpty());
    // 20261026 ZJH 评审 m6：副格键撞上已有的工位名（真有工位叫「多 · CamC」）：那台不单摆格子
    vision::Solution solClash = sol;
    solClash.stations.push_back(mkStation(QStringLiteral("多 · CamC"), {QStringLiteral("CamQ")}));
    const QVector<GridTile> vecClash = planGridTiles(solClash, {});
    QStringList lstKeys;   // 20261026 ZJH 格子键
    for (const GridTile& t : vecClash) lstKeys << t.strKey;
    CHECK(lstKeys == (QStringList{QStringLiteral("单"), QStringLiteral("多"), QStringLiteral("多 · CamD"), QStringLiteral("文件"), QStringLiteral("多帧"), QStringLiteral("多 · CamC")}));
    CHECK(vecClash.last().strStation == QStringLiteral("多 · CamC"));   // 20261026 ZJH 最后那格是那个工位自己的
}

TEST_CASE("P2-e2 overlayCameraOf: a multi-camera station maps each image-reading node to the first camera it reads (two-image tools to the first, judges absent); a single-camera station maps nothing") {
    vision::StationDef st = mkStation(QStringLiteral("多"), {QStringLiteral("CamA"), QStringLiteral("CamB")});
    vision::FlowNode nA = mkNode(QStringLiteral("图像源"), QStringLiteral("ImageSource"));     // 20261026 ZJH 空相机 = 第一台
    vision::FlowNode nB = mkNode(QStringLiteral("图像源2"), QStringLiteral("ImageSource"));    // 20261026 ZJH 第二台
    nB.params.set(QStringLiteral("camera"), QStringLiteral("CamB"));
    vision::FlowNode nCalB = mkNode(QStringLiteral("卡尺B"), QStringLiteral("Caliper"));       // 20261026 ZJH 读第二台
    nCalB.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源2.image"));
    vision::FlowNode nTile = mkNode(QStringLiteral("拼接"), QStringLiteral("ImageTransform"));  // 20261026 ZJH 两台都读：画在第一张图那台（imageFrom = 第二台）
    nTile.params.set(QStringLiteral("mode"), QStringLiteral("tile"));
    nTile.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源2.image"));
    nTile.params.set(QStringLiteral("imageFromB"), QStringLiteral("图像源.image"));
    vision::FlowNode nJudge = mkNode(QStringLiteral("判定"), QStringLiteral("Judge"));         // 20261026 ZJH 不读图、不引用节点
    vision::FlowNode nGeo = mkNode(QStringLiteral("几何"), QStringLiteral("GeoCalc"));         // 20261026 ZJH 评审 I4：拿卡尺B 的数算几何——画在 CamB 那格
    nGeo.params.set(QStringLiteral("nodeA"), QStringLiteral("卡尺B"));
    nGeo.params.set(QStringLiteral("nodeB"), QStringLiteral("卡尺B"));
    vision::FlowNode nGeo2 = mkNode(QStringLiteral("几何2"), QStringLiteral("GeoCalc"));       // 20261026 ZJH 拿「几何」的数：接着往上找到 CamB
    nGeo2.params.set(QStringLiteral("nodeA"), QStringLiteral("几何"));
    nGeo2.params.set(QStringLiteral("nodeB"), QStringLiteral("几何"));
    vision::FlowNode nLoopA = mkNode(QStringLiteral("环A"), QStringLiteral("GeoCalc"));        // 20261026 ZJH 两个几何互相引用：成环、不转死、没有相机
    nLoopA.params.set(QStringLiteral("nodeA"), QStringLiteral("环B"));
    vision::FlowNode nLoopB = mkNode(QStringLiteral("环B"), QStringLiteral("GeoCalc"));
    nLoopB.params.set(QStringLiteral("nodeA"), QStringLiteral("环A"));
    st.flow.nodes << nA << nB << nCalB << nTile << nJudge << nGeo << nGeo2 << nLoopA << nLoopB;
    const QHash<QString, QString> m = overlayCameraOf(st, reg());
    CHECK(m.value(QStringLiteral("图像源")) == QStringLiteral("CamA"));
    CHECK(m.value(QStringLiteral("图像源2")) == QStringLiteral("CamB"));
    CHECK(m.value(QStringLiteral("卡尺B")) == QStringLiteral("CamB"));
    CHECK(m.value(QStringLiteral("拼接")) == QStringLiteral("CamB"));
    CHECK_FALSE(m.contains(QStringLiteral("判定")));
    CHECK(m.value(QStringLiteral("几何")) == QStringLiteral("CamB"));
    CHECK(m.value(QStringLiteral("几何2")) == QStringLiteral("CamB"));
    CHECK_FALSE(m.contains(QStringLiteral("环A")));
    CHECK_FALSE(m.contains(QStringLiteral("环B")));
    vision::StationDef stOne = st;   // 20261026 ZJH 单相机：不拆
    stOne.lstCameras = {QStringLiteral("CamA")};
    CHECK(overlayCameraOf(stOne, reg()).isEmpty());
}

TEST_CASE("P2-e2 recordViewForTile: the first tile keeps the main frame and the overlays not owned by another tile (first camera, non-image nodes, misspelled cameras); a camera tile takes that camera's reduced image from the outlet, else the peer frame of the main frame, and only its nodes' overlays; a missing camera leaves no frame; verdict and part number carry over; no node map keeps everything") {
    const QStringList lstCams{QStringLiteral("CamA"), QStringLiteral("CamB"), QStringLiteral("CamC")};   // 20261026 ZJH 三台
    auto pMainMut = std::make_shared<abi::Frame>();   // 20261026 ZJH 主帧（CamA）挂 CamB 的同组帧（CamC 这一轮没到）
    pMainMut->strCamera = QStringLiteral("CamA");
    pMainMut->nPartNo = 42;
    const abi::FramePtr pPeerB = mkFrame(QStringLiteral("CamB"));
    pMainMut->vecPeers.push_back(pPeerB);
    const abi::FramePtr pMain = pMainMut;
    auto pPack = std::make_shared<vision::DisplayPack>();   // 20261026 ZJH 图元：主相机、第二台、不读图、配错相机名的各一条
    pPack->overlays << mkOverlay(QStringLiteral("定位A")) << mkOverlay(QStringLiteral("定位B")) << mkOverlay(QStringLiteral("判定"))
                    << mkOverlay(QStringLiteral("配错")) << mkOverlay(QStringLiteral("定位C"));
    pPack->bOk = false;
    RecordView v;   // 20261026 ZJH 这一轮
    v.strStation = QStringLiteral("多");
    v.bOk = false;
    v.bHasFrame = true;
    v.pFrame = pMain;
    v.pDisplay = pPack;
    v.nPartNo = 42;
    const QHash<QString, QString> mapNodeCam{{QStringLiteral("定位A"), QStringLiteral("CamA")}, {QStringLiteral("定位B"), QStringLiteral("CamB")},
                                             {QStringLiteral("配错"), QStringLiteral("CamZ")}, {QStringLiteral("定位C"), QStringLiteral("CamC")}};
    const GridTile tMain{QStringLiteral("多"), QStringLiteral("多"), QString(), QString()};
    const GridTile tB{QStringLiteral("多 · CamB"), QStringLiteral("多"), QStringLiteral("CamB"), QString()};
    const GridTile tC{QStringLiteral("多 · CamC"), QStringLiteral("多"), QStringLiteral("CamC"), QString()};

    // 20261026 ZJH 主格：主帧、主格的图元（CamA、不读图、配错的）
    const RecordView rMain = recordViewForTile(v, tMain, lstCams, mapNodeCam);
    CHECK(rMain.pFrame == pMain);
    CHECK(overlayNodes(rMain) == (QStringList{QStringLiteral("定位A"), QStringLiteral("判定"), QStringLiteral("配错")}));
    CHECK(v.pDisplay->overlays.size() == 5);   // 20261026 ZJH 原包不动（拷一份改）
    // 20261026 ZJH 副格：没经过出口——从主帧的同组帧里找
    const RecordView rB = recordViewForTile(v, tB, lstCams, mapNodeCam);
    CHECK(rB.pFrame == pPeerB);
    CHECK_FALSE(rB.pReduced);
    CHECK(overlayNodes(rB) == QStringList{QStringLiteral("定位B")});
    CHECK(rB.nPartNo == 42);
    CHECK(rB.bOk == v.bOk);
    CHECK(rB.bHasFrame);
    // 20261026 ZJH 这一轮没有 CamC 的帧：帧空、图元照拆（判定与件号照样上格）
    const RecordView rC = recordViewForTile(v, tC, lstCams, mapNodeCam);
    CHECK_FALSE(rC.pFrame);
    CHECK_FALSE(rC.pReduced);
    CHECK(overlayNodes(rC) == QStringList{QStringLiteral("定位C")});

    // 20261026 ZJH 经过显示出口：主帧放掉了，副格拿出口缩的那张（不看主帧——主帧已空）
    RecordView vOut = v;
    vOut.pFrame.reset();
    auto pRedMain = std::make_shared<DisplayImage>();
    vOut.pReduced = pRedMain;
    auto pRedB = std::make_shared<DisplayImage>();
    vOut.vecPeers.push_back(RecordView::PeerImage{QStringLiteral("CamB"), nullptr, pRedB});
    const RecordView rOutMain = recordViewForTile(vOut, tMain, lstCams, mapNodeCam);
    CHECK(rOutMain.pReduced == pRedMain);
    CHECK(rOutMain.vecPeers.isEmpty());   // 20261026 ZJH 一格只画一张：不往下带
    const RecordView rOutB = recordViewForTile(vOut, tB, lstCams, mapNodeCam);
    CHECK(rOutB.pReduced == pRedB);
    CHECK_FALSE(rOutB.pFrame);
    CHECK(rOutB.vecPeers.isEmpty());
    const RecordView rOutC = recordViewForTile(vOut, tC, lstCams, mapNodeCam);   // 20261026 ZJH 出口没给 CamC、主帧也放掉了：没有它的图（不拿 CamB 的顶上）
    CHECK_FALSE(rOutC.pReduced);
    CHECK_FALSE(rOutC.pFrame);
    // 20261026 ZJH 出口给了源帧（缩失败）：带源帧
    RecordView vFail = vOut;
    vFail.vecPeers = {RecordView::PeerImage{QStringLiteral("CamB"), pPeerB, nullptr}};
    CHECK(recordViewForTile(vFail, tB, lstCams, mapNodeCam).pFrame == pPeerB);

    // 20261026 ZJH 没有节点表（单相机工位）：原样（图元一条不少）
    const RecordView rAll = recordViewForTile(v, tMain, lstCams, {});
    CHECK(rAll.pDisplay == v.pDisplay);
    CHECK(rAll.pFrame == pMain);
    // 20261026 ZJH 评审 m2：没有节点表的副格什么图元都不收（不把第一台坐标的图元叠到这台图上）；第一格照收全部
    CHECK(overlayNodes(recordViewForTile(v, tB, lstCams, {})).isEmpty());
    CHECK(overlayNodes(recordViewForTile(v, tMain, lstCams, {})).size() == 5);
    // 20261026 ZJH 没有显示包（超时记录）：不崩
    RecordView vNoPack = v;
    vNoPack.pDisplay.reset();
    CHECK_FALSE(recordViewForTile(vNoPack, tB, lstCams, mapNodeCam).pDisplay);
}
