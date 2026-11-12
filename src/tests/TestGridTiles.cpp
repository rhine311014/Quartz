// 20261026 ZJH P2-e2（设计 docs/superpowers/specs/2026-10-26-quartz-p2e-production-design.md 裁定 P2e-6）：生产网格的格子规划——
// 多相机检测工位每台相机一格（第一格键 = 工位名、画主帧；第二台起键「工位 · 相机」），一条记录拆给几格（各画各的帧、只叠读那台的节点的图元）
#include "GridTiles.h"
#include "AssemblyDef.h"   // 20261026 ZJH P2-e2b：装配定义（核拍照位置表读得出）
#include "DisplayPack.h"
#include "PluginHost.h"
#include "Solution.h"
#include "Station.h"
#include "StationFrameSource.h"   // 20261111 ZJH routeFrameTag
#include "ToolRegistry.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QJsonArray>    // 20261026 ZJH P2-e2b：拍照位置表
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

// 20261026 ZJH P2-e2b：装配位置工位按相机合格
TEST_CASE("P2-e2b planGridTiles assembly: position stations merge per camera in position-table order (key = the first non-calib position, the rest aliases, calib points join their camera and only get a tile of their own when the camera has nothing else); each frame names its position and mark; an unreadable assembly definition keeps one tile per position station") {
    vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("装配网格"));
    const QString kAsm = QStringLiteral("装配A");
    QJsonArray arrPos;   // 20261026 ZJH 拍照位置表：相机1 标定点 + 目标1 + 对象1，相机2 目标2 + 对象2，相机3 只有标定点
    const auto fnPos = [&arrPos, &kAsm](const QString& strName, const QString& strCam, const QString& strRole, int nPoint) {
        QJsonObject o;
        o.insert(QStringLiteral("name"), strName);
        o.insert(QStringLiteral("camera"), strCam);
        o.insert(QStringLiteral("role"), strRole);
        o.insert(QStringLiteral("point"), nPoint);
        o.insert(QStringLiteral("station"), kAsm + QStringLiteral("·") + strName);
        arrPos.append(o);
    };
    fnPos(QStringLiteral("标1"), QStringLiteral("相机1"), QStringLiteral("calib"), 0);
    fnPos(QStringLiteral("目标1"), QStringLiteral("相机1"), QStringLiteral("target"), 1);
    fnPos(QStringLiteral("对象1"), QStringLiteral("相机1"), QStringLiteral("object"), 1);
    fnPos(QStringLiteral("目标2"), QStringLiteral("相机2"), QStringLiteral("target"), 2);
    fnPos(QStringLiteral("对象2"), QStringLiteral("相机2"), QStringLiteral("object"), 2);
    fnPos(QStringLiteral("标3"), QStringLiteral("相机3"), QStringLiteral("calib"), 0);
    QJsonObject asmObj;
    asmObj.insert(QStringLiteral("positions"), arrPos);
    vision::StationDef stAsm = mkStation(kAsm, {});
    stAsm.extra.insert(QLatin1String(vision::kAssemblyKey), asmObj);
    sol.stations.push_back(mkStation(QStringLiteral("检测"), {QStringLiteral("CamX")}));
    sol.stations.push_back(stAsm);
    for (const QJsonValue& v : arrPos) {   // 20261026 ZJH 位置工位（方案顺序 = 表顺序）
        vision::StationDef st = mkStation(v.toObject().value(QStringLiteral("station")).toString(), {v.toObject().value(QStringLiteral("camera")).toString()});
        st.extra.insert(QStringLiteral("assemblyOwner"), kAsm);
        sol.stations.push_back(st);
    }
    // 20261026 ZJH 先核装配定义读得出（字段名照 AssemblyDef::fromJson）
    assembly::AssemblyDef def;
    QString strErr;
    REQUIRE_MESSAGE(assembly::AssemblyDef::fromJson(asmObj, &def, &strErr), strErr.toStdString());
    REQUIRE(def.vecPositions.size() == 6);

    const QVector<GridTile> vec = planGridTiles(sol, [](const vision::StationDef&) { return QStringLiteral("软触发"); });
    REQUIRE(vec.size() == 4);   // 20261026 ZJH 检测 + 三台相机
    CHECK(vec.at(0).strKey == QStringLiteral("检测"));
    const GridTile& t1 = vec.at(1);   // 20261026 ZJH 相机1：键 = 目标1（标定点不当键）
    CHECK(t1.strKey == kAsm + QStringLiteral("·目标1"));
    CHECK(t1.strStation == t1.strKey);
    CHECK(t1.lstAlias == (QStringList{kAsm + QStringLiteral("·标1"), kAsm + QStringLiteral("·对象1")}));
    CHECK(t1.strTitle == QStringLiteral("装配A · 相机1 · 目标1、对象1 · 软触发"));   // 20261026 ZJH 标定点不列
    CHECK(t1.mapFrameTitle.value(kAsm + QStringLiteral("·对象1")) == QStringLiteral("装配A · 相机1 · 对象1（对象 1 · Mark） · 软触发"));
    CHECK(t1.mapFrameTitle.value(kAsm + QStringLiteral("·标1")) == QStringLiteral("装配A · 相机1 · 标1（标定点 · Mark） · 软触发"));
    CHECK(t1.mapFrameTitle.size() == 3);
    const GridTile& t2 = vec.at(2);   // 20261026 ZJH 相机2
    CHECK(t2.strKey == kAsm + QStringLiteral("·目标2"));
    CHECK(t2.lstAlias == QStringList{kAsm + QStringLiteral("·对象2")});
    const GridTile& t3 = vec.at(3);   // 20261026 ZJH 相机3 只有标定点：给它一格（标定走位时看得到图）
    CHECK(t3.strKey == kAsm + QStringLiteral("·标3"));
    CHECK(t3.lstAlias.isEmpty());
    CHECK(t3.strTitle == QStringLiteral("装配A · 相机3 · 标3 · 软触发"));
    // 20261026 ZJH 装配定义读不出（positions 不是数组）：位置工位照旧一个一格
    vision::Solution solBad = sol;
    QJsonObject asmBad;
    asmBad.insert(QStringLiteral("positions"), QStringLiteral("坏的"));
    solBad.stations[1].extra.insert(QLatin1String(vision::kAssemblyKey), asmBad);
    const QVector<GridTile> vecBad = planGridTiles(solBad, {});
    REQUIRE(vecBad.size() == 7);
    CHECK(vecBad.at(1).strKey == kAsm + QStringLiteral("·标1"));
    CHECK(vecBad.at(1).lstAlias.isEmpty());
    CHECK(vecBad.at(1).strTitle.isEmpty());
}

// 20261026 ZJH P2-e2b 评审补：归别的装配工位的位置工位不并；料写 Mark 序号；格子摆在键那个位置工位在方案里的位置（后面的普通工位照旧在后）；从机执行的位置工位不摆
TEST_CASE("P2-e2b planGridTiles assembly edges: a position station owned by another assembly is not merged, a part position names its mark index, the merged tile sits where its key station is in the solution, a slave-run position is not drawn") {
    vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("装配边角"));
    const QString kAsm = QStringLiteral("装配A");   // 20261026 ZJH 被测装配工位
    QJsonArray arrPos;   // 20261026 ZJH 拍照位置表：相机1 目标1 + 料1；相机2 目标2（归装配B）；相机3 对象3（从机执行）
    const auto fnPos = [&arrPos, &kAsm](const QString& strName, const QString& strCam, const QString& strRole, int nPoint) {
        QJsonObject o;   // 20261026 ZJH 一行
        o.insert(QStringLiteral("name"), strName);
        o.insert(QStringLiteral("camera"), strCam);
        o.insert(QStringLiteral("role"), strRole);
        o.insert(QStringLiteral("point"), nPoint);
        o.insert(QStringLiteral("station"), kAsm + QStringLiteral("·") + strName);
        arrPos.append(o);
    };
    fnPos(QStringLiteral("目标1"), QStringLiteral("相机1"), QStringLiteral("target"), 1);
    fnPos(QStringLiteral("料1"), QStringLiteral("相机1"), QStringLiteral("part"), 2);
    fnPos(QStringLiteral("目标2"), QStringLiteral("相机2"), QStringLiteral("target"), 2);
    fnPos(QStringLiteral("对象3"), QStringLiteral("相机3"), QStringLiteral("object"), 3);
    QJsonObject asmObj;   // 20261026 ZJH 装配段
    asmObj.insert(QStringLiteral("positions"), arrPos);
    vision::StationDef stAsm = mkStation(kAsm, {});
    stAsm.extra.insert(QLatin1String(vision::kAssemblyKey), asmObj);
    const auto fnPosSt = [&kAsm](const QString& strName, const QString& strCam, const QString& strOwner) {   // 20261026 ZJH 一个位置工位
        vision::StationDef st = mkStation(kAsm + QStringLiteral("·") + strName, {strCam});
        st.extra.insert(QStringLiteral("assemblyOwner"), strOwner);
        return st;
    };
    sol.stations.push_back(fnPosSt(QStringLiteral("料1"), QStringLiteral("相机1"), kAsm));   // 20261026 ZJH 料1 在方案里排在目标1 前面
    sol.stations.push_back(stAsm);
    sol.stations.push_back(fnPosSt(QStringLiteral("目标1"), QStringLiteral("相机1"), kAsm));
    sol.stations.push_back(fnPosSt(QStringLiteral("目标2"), QStringLiteral("相机2"), QStringLiteral("装配B")));   // 20261026 ZJH 归装配B：不并
    vision::StationDef stSlave = fnPosSt(QStringLiteral("对象3"), QStringLiteral("相机3"), kAsm);   // 20261026 ZJH 从机执行：不摆
    stSlave.strExecutor = QStringLiteral("slave:B");
    sol.stations.push_back(stSlave);
    sol.stations.push_back(mkStation(QStringLiteral("检测"), {QStringLiteral("CamX")}));   // 20261026 ZJH 装配后面的普通工位
    const QVector<GridTile> vec = planGridTiles(sol, [](const vision::StationDef&) { return QStringLiteral("软"); });
    QStringList lstKeys;   // 20261026 ZJH 格子键（方案顺序）
    for (const GridTile& t : vec) lstKeys << t.strKey;
    // 20261026 ZJH 相机1 的格子键是目标1（不是标定点、表里第一个）、摆在目标1 在方案里的位置；料1 是别名不单摆；目标2 归别人：自己一格；对象3 从机：不摆
    CHECK(lstKeys == (QStringList{kAsm + QStringLiteral("·目标1"), kAsm + QStringLiteral("·目标2"), QStringLiteral("检测")}));
    REQUIRE(vec.size() == 3);
    CHECK(vec.at(0).lstAlias == QStringList{kAsm + QStringLiteral("·料1")});
    CHECK(vec.at(0).mapFrameTitle.value(kAsm + QStringLiteral("·料1")) == QStringLiteral("装配A · 相机1 · 料1（料 Mark2 · Mark） · 软"));   // 20261026 ZJH 料写 Mark 序号
    CHECK(vec.at(1).lstAlias.isEmpty());
    CHECK(vec.at(1).mapFrameTitle.isEmpty());   // 20261026 ZJH 不是合格格
}

// 20261026 ZJH P2-g3（裁定 P2g-8）：位置设了「看哪个 Mark」，合格格里来了它那一帧时标题写它（不再拿 Mark 节点名当看哪个）
TEST_CASE("P2-g3 production grid: a position's look-at names the mark in its frame title") {
    const QString kAsm = QStringLiteral("装配A");   // 20261026 ZJH 被测装配工位
    vision::Solution sol;
    assembly::AssemblyDef def;
    assembly::AsmPosition p;
    p.strName = QStringLiteral("上料1");
    p.strCamera = QStringLiteral("相机1");
    p.eRole = assembly::AsmRole::TargetRef;
    p.nPoint = 1;
    p.strStation = kAsm + QStringLiteral("·上料1");
    p.strLookAt = QStringLiteral("左上角");
    def.vecPositions = {p};
    vision::StationDef stAsm = mkStation(kAsm, {});
    stAsm.extra.insert(QLatin1String(vision::kAssemblyKey), def.toJson());
    sol.stations.push_back(stAsm);
    vision::StationDef st = mkStation(p.strStation, {QStringLiteral("相机1")});
    st.extra.insert(QStringLiteral("assemblyOwner"), kAsm);
    sol.stations.push_back(st);
    const QVector<GridTile> vec = planGridTiles(sol, [](const vision::StationDef&) { return QStringLiteral("软"); });
    REQUIRE(vec.size() == 1);
    CHECK(vec.at(0).mapFrameTitle.value(p.strStation) == QStringLiteral("装配A · 相机1 · 上料1（目标+对象 1 · 看 左上角） · 软"));
}

// 20261106 ZJH 现场简化 P3（用户 11-06：双位置运行时只有一个位置在显示抓取结果）：合格格把同一台相机别的位置在窗口内到的结果一起画、各带位置名，
// 这一帧自己的压在最上；过期的不画；这一条没带显示包照旧
TEST_CASE("FieldSimplify P3 merged tile: the other positions' fresh overlays are drawn with the own ones under their position names; stale ones are dropped") {
    const auto fnPack = [](double dCol, double dRow) {
        auto p = std::make_shared<vision::DisplayPack>();
        abi::OverlayItem it;
        it.kind = abi::OverlayKind::Polyline;
        it.pts = {QPointF(dCol, dRow), QPointF(dCol + 10.0, dRow + 10.0)};
        p->overlays = {it};
        p->bOk = true;
        return std::shared_ptr<const vision::DisplayPack>(p);
    };
    const auto pT1 = fnPack(100.0, 200.0);
    const auto pT2 = fnPack(500.0, 210.0);
    const QString strT1 = QStringLiteral("装配1") + QChar(0x00B7) + QStringLiteral("目标1");
    const QString strT2 = QStringLiteral("装配1") + QChar(0x00B7) + QStringLiteral("目标2");
    const QVector<QPair<QString, TileShot>> vecOthers{{strT1, TileShot{pT1, 1000}}, {strT2, TileShot{pT2, 900}}};
    const auto pOut = mergeTileShots(strT2, pT2, vecOthers, 1500, 3000);
    REQUIRE(pOut);
    REQUIRE(pOut->overlays.size() == 4);   // 20261106 ZJH 两行位置名 + 两条图元（自己那条旧的不重复画）
    QStringList lstNames;
    for (const abi::OverlayItem& it : pOut->overlays) {
        if (it.kind == abi::OverlayKind::Text) lstNames << it.strText;
    }
    CHECK(lstNames == QStringList{QStringLiteral("目标1"), QStringLiteral("目标2")});
    CHECK(pOut->overlays.last().pts.first().x() == doctest::Approx(500.0));   // 20261106 ZJH 自己的在最后（压在最上）
    CHECK(pOut->bOk);
    // 20261106 ZJH 目标1 那份过了 3 s：不画
    const auto pStale = mergeTileShots(strT2, pT2, vecOthers, 5000, 3000);
    REQUIRE(pStale);
    CHECK(pStale->overlays.size() == 2);
    CHECK(mergeTileShots(strT2, nullptr, vecOthers, 1500, 3000) == nullptr);
    CHECK(positionNameOf(strT1) == QStringLiteral("目标1"));
    CHECK(positionNameOf(QStringLiteral("检测1")) == QStringLiteral("检测1"));
}

// ================================ 20261111 ZJH 多图像源（文件 / 文件夹）工位：每一路一格 ================================
namespace {
// 20261111 ZJH 文件 / 文件夹多源工位：两个图像源（流程顺序 Z源、A源）+ 各自下游一个卡尺 + 一个接在 A 路卡尺后面的判定
vision::StationDef mkRouteStation(const QString& strName) {
    vision::StationDef st = mkStation(strName, {});   // 20261111 ZJH 文件来源：工位相机表空
    vision::FlowNode nZ = mkNode(QStringLiteral("Z源"), QStringLiteral("ImageSource"));
    nZ.params.set(QStringLiteral("source"), QStringLiteral("folder"));
    vision::FlowNode nA = mkNode(QStringLiteral("A源"), QStringLiteral("ImageSource"));
    nA.params.set(QStringLiteral("source"), QStringLiteral("file"));
    vision::FlowNode nCalZ = mkNode(QStringLiteral("卡尺Z"), QStringLiteral("Caliper"));
    vision::FlowNode nCalA = mkNode(QStringLiteral("卡尺A"), QStringLiteral("Caliper"));
    vision::FlowNode nJudge = mkNode(QStringLiteral("判定"), QStringLiteral("Judge"));   // 20261111 ZJH 接在 A 路卡尺后面：跟着 A 路走
    st.flow.nodes << nZ << nA << nCalZ << nCalA << nJudge;
    st.flow.edges << vision::FlowEdge{QStringLiteral("Z源"), QStringLiteral("卡尺Z"), QString()}
                  << vision::FlowEdge{QStringLiteral("A源"), QStringLiteral("卡尺A"), QString()}
                  << vision::FlowEdge{QStringLiteral("卡尺A"), QStringLiteral("判定"), QString()};
    return st;
}
}   // namespace

TEST_CASE("Routes planGridTiles: a station with two file/folder image sources gets one tile per route (first keyed by the station with the first source in the header, the other keyed station - node with its route tag); a single file source stays one tile; camera stations are unchanged") {
    vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("路网格"));
    sol.stations.push_back(mkRouteStation(QStringLiteral("双源")));
    const auto fnTrig = [](const vision::StationDef& st) { return QStringLiteral("T(") + st.strName + QStringLiteral(")"); };
    const QVector<GridTile> vec = planGridTiles(sol, fnTrig);
    REQUIRE(vec.size() == 2);
    CHECK(vec.at(0) == (GridTile{QStringLiteral("双源"), QStringLiteral("双源"), QString(), QStringLiteral("Z源 · T(双源)")}));   // 20261111 ZJH 第一格：键 = 工位名、标题写第一路图像源名
    CHECK(vec.at(1) == (GridTile{QStringLiteral("双源 · A源"), QStringLiteral("双源"), vision::routeFrameTag(QStringLiteral("A源")), QStringLiteral("T(双源)")}));
    // 20261111 ZJH 停用第二路：只剩一路，退回一格、标题原样
    vision::Solution solOne = sol;
    solOne.stations[0].flow.nodes[1].bEnabled = false;
    const QVector<GridTile> vecOne = planGridTiles(solOne, fnTrig);
    REQUIRE(vecOne.size() == 1);
    CHECK(vecOne.at(0) == (GridTile{QStringLiteral("双源"), QStringLiteral("双源"), QString(), QStringLiteral("T(双源)")}));
    // 20261111 ZJH 副格键撞上已有工位名：那一路不单摆格子
    vision::Solution solClash = sol;
    solClash.stations.push_back(mkStation(QStringLiteral("双源 · A源"), {QStringLiteral("CamQ")}));
    const QVector<GridTile> vecClash = planGridTiles(solClash, {});
    QStringList lstKeys;   // 20261111 ZJH 格子键
    for (const GridTile& t : vecClash) lstKeys << t.strKey;
    CHECK(lstKeys == (QStringList{QStringLiteral("双源"), QStringLiteral("双源 · A源")}));   // 20261111 ZJH 第二个键是那个工位自己的，不是路格
    CHECK(vecClash.last().strStation == QStringLiteral("双源 · A源"));
    // 20261111 ZJH 路的相机表：多源 = 各路标签（流程顺序）；单源照旧空；相机 >= 2 台照旧是相机名
    CHECK(tileRoutesOf(sol.stations[0]) == (QStringList{vision::routeFrameTag(QStringLiteral("Z源")), vision::routeFrameTag(QStringLiteral("A源"))}));
    CHECK(tileRoutesOf(solOne.stations[0]).isEmpty());
    CHECK(tileRoutesOf(mkStation(QStringLiteral("多"), {QStringLiteral("CamA"), QStringLiteral("CamB")})) == (QStringList{QStringLiteral("CamA"), QStringLiteral("CamB")}));
}

TEST_CASE("Routes overlayRouteOf: nodes map to the route tag of the image source they hang under (downstream nodes follow their source); camera stations delegate to overlayCameraOf; a station left with one source maps nothing") {
    const vision::StationDef st = mkRouteStation(QStringLiteral("双源"));
    const QHash<QString, QString> m = overlayRouteOf(st, reg());
    const QString strTagZ = vision::routeFrameTag(QStringLiteral("Z源"));   // 20261111 ZJH Z 路标签
    const QString strTagA = vision::routeFrameTag(QStringLiteral("A源"));   // 20261111 ZJH A 路标签
    CHECK(m.value(QStringLiteral("Z源")) == strTagZ);
    CHECK(m.value(QStringLiteral("卡尺Z")) == strTagZ);
    CHECK(m.value(QStringLiteral("A源")) == strTagA);
    CHECK(m.value(QStringLiteral("卡尺A")) == strTagA);
    CHECK(m.value(QStringLiteral("判定")) == strTagA);   // 20261111 ZJH 判定接在 A 路卡尺后面：图元跟 A 路
    // 20261111 ZJH 只剩一路（第二路停用）：不拆
    vision::StationDef stOne = st;
    stOne.flow.nodes[1].bEnabled = false;
    CHECK(overlayRouteOf(stOne, reg()).isEmpty());
    // 20261111 ZJH 相机工位：同 overlayCameraOf
    vision::StationDef stCam = mkStation(QStringLiteral("多"), {QStringLiteral("CamA"), QStringLiteral("CamB")});
    vision::FlowNode nB = mkNode(QStringLiteral("图像源2"), QStringLiteral("ImageSource"));
    nB.params.set(QStringLiteral("camera"), QStringLiteral("CamB"));
    stCam.flow.nodes << nB;
    CHECK(overlayRouteOf(stCam, reg()) == overlayCameraOf(stCam, reg()));
    CHECK(overlayRouteOf(stCam, reg()).value(QStringLiteral("图像源2")) == QStringLiteral("CamB"));
}

TEST_CASE("Routes recordViewForTile: each route's tile takes its own route's frame (main frame, outlet-reduced peer image or the main frame's peer); the main frame replaced by the second route leaves the first tile empty; an empty strFrameCamera means the first route; overlays split by route") {
    const QString strTagZ = vision::routeFrameTag(QStringLiteral("Z源"));   // 20261111 ZJH Z 路标签（流程第一路）
    const QString strTagA = vision::routeFrameTag(QStringLiteral("A源"));   // 20261111 ZJH A 路标签
    const QStringList lstRoutes{strTagZ, strTagA};
    auto pMainMut = std::make_shared<abi::Frame>();   // 20261111 ZJH 主帧（Z 路）挂 A 路的同组帧
    pMainMut->strCamera = strTagZ;
    pMainMut->nPartNo = 5;
    const abi::FramePtr pPeerA = mkFrame(strTagA);
    pMainMut->vecPeers.push_back(pPeerA);
    const abi::FramePtr pMain = pMainMut;
    auto pPack = std::make_shared<vision::DisplayPack>();   // 20261111 ZJH 图元：Z 路、A 路、不在表里（杂项）各一条
    pPack->overlays << mkOverlay(QStringLiteral("卡尺Z")) << mkOverlay(QStringLiteral("卡尺A")) << mkOverlay(QStringLiteral("杂项"));
    RecordView v;
    v.strStation = QStringLiteral("双源");
    v.bHasFrame = true;
    v.pFrame = pMain;
    v.pDisplay = pPack;
    v.nPartNo = 5;
    v.strFrameCamera = strTagZ;
    const QHash<QString, QString> mapNodeRoute{{QStringLiteral("卡尺Z"), strTagZ}, {QStringLiteral("卡尺A"), strTagA}};
    const GridTile tMain{QStringLiteral("双源"), QStringLiteral("双源"), QString(), QString()};
    const GridTile tA{QStringLiteral("双源 · A源"), QStringLiteral("双源"), strTagA, QString()};
    // 20261111 ZJH 没经过出口：主格 = 主帧 + Z 路与不在表里的图元；A 格 = 主帧的同组帧 + A 路的图元
    const RecordView rMain = recordViewForTile(v, tMain, lstRoutes, mapNodeRoute);
    CHECK(rMain.pFrame == pMain);
    CHECK(overlayNodes(rMain) == (QStringList{QStringLiteral("卡尺Z"), QStringLiteral("杂项")}));
    const RecordView rA = recordViewForTile(v, tA, lstRoutes, mapNodeRoute);
    CHECK(rA.pFrame == pPeerA);
    CHECK(overlayNodes(rA) == QStringList{QStringLiteral("卡尺A")});
    CHECK(rA.nPartNo == 5);
    // 20261111 ZJH strFrameCamera 为空：当第一路
    RecordView vEmpty = v;
    vEmpty.strFrameCamera.clear();
    CHECK(recordViewForTile(vEmpty, tMain, lstRoutes, mapNodeRoute).pFrame == pMain);
    CHECK(recordViewForTile(vEmpty, tA, lstRoutes, mapNodeRoute).pFrame == pPeerA);
    // 20261111 ZJH 经过显示出口：主帧放掉，主格拿缩图、A 格拿出口缩的那张
    RecordView vOut = v;
    vOut.pFrame.reset();
    auto pRedMain = std::make_shared<DisplayImage>();
    auto pRedA = std::make_shared<DisplayImage>();
    vOut.pReduced = pRedMain;
    vOut.vecPeers.push_back(RecordView::PeerImage{strTagA, nullptr, pRedA});
    CHECK(recordViewForTile(vOut, tMain, lstRoutes, mapNodeRoute).pReduced == pRedMain);
    const RecordView rOutA = recordViewForTile(vOut, tA, lstRoutes, mapNodeRoute);
    CHECK(rOutA.pReduced == pRedA);
    CHECK_FALSE(rOutA.pFrame);
    CHECK(rOutA.vecPeers.isEmpty());
    // 20261111 ZJH 主帧被 A 路顶替（Z 路这一轮读图失败）：主帧是 A 的图——A 格拿主帧 / 主帧的缩图，Z 格什么图都没有
    RecordView vSwap = v;
    auto pSwapMut = std::make_shared<abi::Frame>();
    pSwapMut->strCamera = strTagA;
    const abi::FramePtr pSwap = pSwapMut;
    vSwap.pFrame = pSwap;
    vSwap.strFrameCamera = strTagA;
    const RecordView rSwapMain = recordViewForTile(vSwap, tMain, lstRoutes, mapNodeRoute);
    CHECK_FALSE(rSwapMain.pFrame);                  // 20261111 ZJH Z 格：没图（不能把 A 的图画在 Z 格上）
    CHECK_FALSE(rSwapMain.pReduced);
    CHECK(recordViewForTile(vSwap, tA, lstRoutes, mapNodeRoute).pFrame == pSwap);
    RecordView vSwapOut = vSwap;                    // 20261111 ZJH 同上，经过出口（主帧放掉、只剩缩图）
    vSwapOut.pFrame.reset();
    vSwapOut.pReduced = pRedMain;
    CHECK_FALSE(recordViewForTile(vSwapOut, tMain, lstRoutes, mapNodeRoute).pReduced);
    CHECK(recordViewForTile(vSwapOut, tA, lstRoutes, mapNodeRoute).pReduced == pRedMain);
    // 20261111 ZJH 没有显示包：不崩
    RecordView vNoPack = v;
    vNoPack.pDisplay.reset();
    CHECK_FALSE(recordViewForTile(vNoPack, tA, lstRoutes, mapNodeRoute).pDisplay);
}

// ================================ 20261111 ZJH 混合工位（相机来源 + 启用着的读盘图像源）：读盘路各占一格 ================================
namespace {
// 20261111 ZJH 混合工位：cameras = lstCams；流程 = 相机源（读第一台）+ [相机源2（读第二台）]+ 读盘源「盘源」（camera 参数 = strDiskCamera，可空）+ 各自下游一个卡尺 + 接在盘源卡尺后面的判定
vision::StationDef mkMixedStation(const QString& strName, const QStringList& lstCams, const QString& strDiskCamera, bool bSecondCamSource) {
    vision::StationDef st = mkStation(strName, lstCams);   // 20261111 ZJH 相机来源工位
    vision::FlowNode nCam = mkNode(QStringLiteral("相机源"), QStringLiteral("ImageSource"));   // 20261111 ZJH 第一路：相机（决定工位是相机工位）
    nCam.params.set(QStringLiteral("source"), QStringLiteral("camera"));
    nCam.params.set(QStringLiteral("camera"), lstCams.first());
    vision::FlowNode nDisk = mkNode(QStringLiteral("盘源"), QStringLiteral("ImageSource"));   // 20261111 ZJH 读盘路
    nDisk.params.set(QStringLiteral("source"), QStringLiteral("folder"));
    if (!strDiskCamera.isEmpty()) nDisk.params.set(QStringLiteral("camera"), strDiskCamera);   // 20261111 ZJH 这些图是哪台相机拍的（可空）
    vision::FlowNode nCalCam = mkNode(QStringLiteral("卡尺相机"), QStringLiteral("Caliper"));   // 20261111 ZJH 读相机源的图
    nCalCam.params.set(QStringLiteral("imageFrom"), QStringLiteral("相机源.image"));
    vision::FlowNode nCalDisk = mkNode(QStringLiteral("卡尺盘"), QStringLiteral("Caliper"));   // 20261111 ZJH 读盘源的图
    nCalDisk.params.set(QStringLiteral("imageFrom"), QStringLiteral("盘源.image"));
    vision::FlowNode nJudge = mkNode(QStringLiteral("判定"), QStringLiteral("Judge"));   // 20261111 ZJH 接在盘路卡尺后面：跟着盘路走
    st.flow.nodes << nCam << nDisk << nCalCam << nCalDisk << nJudge;
    st.flow.edges << vision::FlowEdge{QStringLiteral("相机源"), QStringLiteral("卡尺相机"), QString()}
                  << vision::FlowEdge{QStringLiteral("盘源"), QStringLiteral("卡尺盘"), QString()}
                  << vision::FlowEdge{QStringLiteral("卡尺盘"), QStringLiteral("判定"), QString()};
    if (bSecondCamSource) {   // 20261111 ZJH 第二台相机的相机源与它的卡尺
        vision::FlowNode nCam2 = mkNode(QStringLiteral("相机源2"), QStringLiteral("ImageSource"));
        nCam2.params.set(QStringLiteral("source"), QStringLiteral("camera"));
        nCam2.params.set(QStringLiteral("camera"), lstCams.value(1));
        vision::FlowNode nCalCam2 = mkNode(QStringLiteral("卡尺相机2"), QStringLiteral("Caliper"));
        nCalCam2.params.set(QStringLiteral("imageFrom"), QStringLiteral("相机源2.image"));
        st.flow.nodes << nCam2 << nCalCam2;
        st.flow.edges << vision::FlowEdge{QStringLiteral("相机源2"), QStringLiteral("卡尺相机2"), QString()};
    }
    return st;
}
}   // namespace

TEST_CASE("Mixed planGridTiles: a camera station with a folder source gets the camera tiles first (single camera included) and one tile per disk route after them, keyed station - node with the route tag; the title says disk + the source's camera parameter + the node name (camera parameter empty: disk + node name); pure camera and pure disk stations are unchanged") {
    const auto fnTrig = [](const vision::StationDef& st) { return QStringLiteral("T(") + st.strName + QStringLiteral(")"); };
    const QString strTag = vision::routeFrameTag(QStringLiteral("盘源"));   // 20261111 ZJH 读盘路标签
    SUBCASE("two cameras + one disk route with a camera parameter: three tiles") {
        vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("混合"));
        sol.stations.push_back(mkMixedStation(QStringLiteral("混合"), {QStringLiteral("CamA"), QStringLiteral("CamB")}, QStringLiteral("CamB"), true));
        const QVector<GridTile> vec = planGridTiles(sol, fnTrig);
        REQUIRE(vec.size() == 3);
        CHECK(vec.at(0) == (GridTile{QStringLiteral("混合"), QStringLiteral("混合"), QString(), QStringLiteral("CamA · T(混合)")}));   // 20261111 ZJH 相机格照旧
        CHECK(vec.at(1) == (GridTile{QStringLiteral("混合 · CamB"), QStringLiteral("混合"), QStringLiteral("CamB"), QStringLiteral("T(混合)")}));
        const GridTile& tDisk = vec.at(2);   // 20261111 ZJH 读盘格排在相机格后面
        CHECK(tDisk.strKey == QStringLiteral("混合 · 盘源"));
        CHECK(tDisk.strStation == QStringLiteral("混合"));
        CHECK(tDisk.strCamera == strTag);                                                   // 20261111 ZJH 相机字段放路标签
        CHECK(tDisk.strTitle == QStringLiteral("混合 · 读盘 · CamB · 盘源 · T(混合)"));     // 20261111 ZJH camera 参数有值：读盘 · 相机 · 节点名（不只写相机名：会和那台相机的实时格重名）
        CHECK(tDisk.strTitle != vec.at(1).strKey);
        // 20261111 ZJH 读盘路的名字（网格标题与历史角标共用）：camera 参数有值 = 读盘 · 相机 · 节点名；空 = 读盘 · 节点名
        CHECK(diskRouteLabel(sol.stations[0], QStringLiteral("盘源")) == QStringLiteral("读盘 · CamB · 盘源"));
        CHECK(diskRouteLabel(mkMixedStation(QStringLiteral("混合"), {QStringLiteral("CamA")}, QString(), false), QStringLiteral("盘源")) == QStringLiteral("读盘 · 盘源"));
    }
    SUBCASE("single camera + one disk route with an empty camera parameter: two tiles, the title falls back to the node name") {
        vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("混合"));
        sol.stations.push_back(mkMixedStation(QStringLiteral("混合"), {QStringLiteral("CamA")}, QString(), false));
        const QVector<GridTile> vec = planGridTiles(sol, fnTrig);
        REQUIRE(vec.size() == 2);
        CHECK(vec.at(0) == (GridTile{QStringLiteral("混合"), QStringLiteral("混合"), QString(), QStringLiteral("T(混合)")}));   // 20261111 ZJH 单相机格：标题与从前一字不差
        CHECK(vec.at(1).strKey == QStringLiteral("混合 · 盘源"));
        CHECK(vec.at(1).strCamera == strTag);
        CHECK(vec.at(1).strTitle == QStringLiteral("混合 · 读盘 · 盘源 · T(混合)"));
        CHECK(vec.at(1).strHeader == QStringLiteral("读盘 · T(混合)"));   // 20261111 ZJH 弹窗标题 = 键 · strHeader：也看得出是读盘路
        // 20261111 ZJH 没给触发文字：标题不带尾巴
        const QVector<GridTile> vecNoTrig = planGridTiles(sol, {});
        REQUIRE(vecNoTrig.size() == 2);
        CHECK(vecNoTrig.at(1).strTitle == QStringLiteral("混合 · 读盘 · 盘源"));
    }
    SUBCASE("two disk routes: one tile each in flow order, the same camera parameter does not make the titles collide") {
        vision::StationDef st = mkMixedStation(QStringLiteral("混合"), {QStringLiteral("CamA")}, QStringLiteral("CamB"), false);
        vision::FlowNode nDisk2 = mkNode(QStringLiteral("盘源2"), QStringLiteral("ImageSource"));
        nDisk2.params.set(QStringLiteral("source"), QStringLiteral("file"));
        nDisk2.params.set(QStringLiteral("camera"), QStringLiteral("CamB"));
        st.flow.nodes << nDisk2;
        vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("混合"));
        sol.stations.push_back(st);
        const QVector<GridTile> vec = planGridTiles(sol, fnTrig);
        REQUIRE(vec.size() == 3);
        CHECK(vec.at(1).strTitle == QStringLiteral("混合 · 读盘 · CamB · 盘源 · T(混合)"));
        CHECK(vec.at(2).strTitle == QStringLiteral("混合 · 读盘 · CamB · 盘源2 · T(混合)"));
        CHECK(vec.at(2).strCamera == vision::routeFrameTag(QStringLiteral("盘源2")));
    }
    SUBCASE("a disabled disk source gets no tile") {
        vision::StationDef st = mkMixedStation(QStringLiteral("混合"), {QStringLiteral("CamA")}, QString(), false);
        st.flow.nodes[1].bEnabled = false;   // 20261111 ZJH 停用盘源
        vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("混合"));
        sol.stations.push_back(st);
        const QVector<GridTile> vec = planGridTiles(sol, fnTrig);
        REQUIRE(vec.size() == 1);
        CHECK(vec.at(0) == (GridTile{QStringLiteral("混合"), QStringLiteral("混合"), QString(), QStringLiteral("T(混合)")}));
    }
    SUBCASE("the disk tile key clashing with a station name is skipped, the other tiles untouched") {
        vision::Solution sol = vision::Solution::makeEmpty(QStringLiteral("混合"));
        sol.stations.push_back(mkMixedStation(QStringLiteral("混合"), {QStringLiteral("CamA")}, QString(), false));
        sol.stations.push_back(mkStation(QStringLiteral("混合 · 盘源"), {QStringLiteral("CamQ")}));
        const QVector<GridTile> vec = planGridTiles(sol, {});
        QStringList lstKeys;
        for (const GridTile& t : vec) lstKeys << t.strKey;
        CHECK(lstKeys == (QStringList{QStringLiteral("混合"), QStringLiteral("混合 · 盘源")}));
        CHECK(vec.last().strStation == QStringLiteral("混合 · 盘源"));   // 20261111 ZJH 第二个键是那个工位自己的，不是读盘格
    }
}

TEST_CASE("Mixed tileRoutesOf / overlayRouteOf: the camera list followed by the disk route tags; nodes under the disk source map to its tag (including a downstream judge), nodes under a camera never do; a single camera + disk station splits too; with the disk source disabled nothing changes") {
    const QString strTag = vision::routeFrameTag(QStringLiteral("盘源"));   // 20261111 ZJH 读盘路标签
    const vision::StationDef stDouble = mkMixedStation(QStringLiteral("混合"), {QStringLiteral("CamA"), QStringLiteral("CamB")}, QString(), true);
    CHECK(tileRoutesOf(stDouble) == (QStringList{QStringLiteral("CamA"), QStringLiteral("CamB"), strTag}));
    const QHash<QString, QString> m = overlayRouteOf(stDouble, reg());
    CHECK(m.value(QStringLiteral("盘源")) == strTag);
    CHECK(m.value(QStringLiteral("卡尺盘")) == strTag);
    CHECK(m.value(QStringLiteral("判定")) == strTag);                          // 20261111 ZJH 接在盘路卡尺后面：图元跟盘路
    CHECK(m.value(QStringLiteral("相机源")) == QStringLiteral("CamA"));        // 20261111 ZJH 相机路的节点不串
    CHECK(m.value(QStringLiteral("卡尺相机")) == QStringLiteral("CamA"));
    CHECK(m.value(QStringLiteral("相机源2")) == QStringLiteral("CamB"));
    CHECK(m.value(QStringLiteral("卡尺相机2")) == QStringLiteral("CamB"));
    // 20261111 ZJH 单相机 + 盘源：也拆（老行为单相机工位不拆）
    const vision::StationDef stSingle = mkMixedStation(QStringLiteral("混合"), {QStringLiteral("CamA")}, QString(), false);
    CHECK(tileRoutesOf(stSingle) == (QStringList{QStringLiteral("CamA"), strTag}));
    const QHash<QString, QString> mSingle = overlayRouteOf(stSingle, reg());
    CHECK(mSingle.value(QStringLiteral("卡尺盘")) == strTag);
    CHECK(mSingle.value(QStringLiteral("判定")) == strTag);
    CHECK_FALSE(mSingle.contains(QStringLiteral("卡尺相机")));                 // 20261111 ZJH 单相机的相机路节点不在表里 = 画在主格
    CHECK_FALSE(mSingle.contains(QStringLiteral("相机源")));
    // 20261111 ZJH 盘源停用：回到老行为（单相机不拆、不加路标签）
    vision::StationDef stOff = stSingle;
    stOff.flow.nodes[1].bEnabled = false;
    CHECK(tileRoutesOf(stOff) == QStringList{QStringLiteral("CamA")});
    CHECK(overlayRouteOf(stOff, reg()).isEmpty());
}

TEST_CASE("Mixed recordViewForTile: the camera tile keeps the camera frame and only the camera-side overlays, the disk tile takes the disk shell from the main frame's peers (or the outlet's reduced image) and only the disk-side overlays; no disk image this round leaves the disk tile empty") {
    const QString strTag = vision::routeFrameTag(QStringLiteral("盘源"));   // 20261111 ZJH 读盘路标签
    const QStringList lstRoutes{QStringLiteral("CamA"), strTag};   // 20261111 ZJH 单相机 + 读盘路
    auto pMainMut = std::make_shared<abi::Frame>();   // 20261111 ZJH 主帧（相机）挂读盘外壳
    pMainMut->strCamera = QStringLiteral("CamA");
    pMainMut->nPartNo = 8;
    const abi::FramePtr pShell = mkFrame(strTag);
    pMainMut->vecPeers.push_back(pShell);
    const abi::FramePtr pMain = pMainMut;
    auto pPack = std::make_shared<vision::DisplayPack>();   // 20261111 ZJH 图元：相机路、盘路、不在表里（杂项）各一条
    pPack->overlays << mkOverlay(QStringLiteral("卡尺相机")) << mkOverlay(QStringLiteral("卡尺盘")) << mkOverlay(QStringLiteral("杂项"));
    RecordView v;
    v.strStation = QStringLiteral("混合");
    v.bHasFrame = true;
    v.pFrame = pMain;
    v.pDisplay = pPack;
    v.nPartNo = 8;
    v.strFrameCamera = QStringLiteral("CamA");
    const QHash<QString, QString> mapNode{{QStringLiteral("卡尺盘"), strTag}};
    const GridTile tMain{QStringLiteral("混合"), QStringLiteral("混合"), QString(), QString()};
    const GridTile tDisk{QStringLiteral("混合 · 盘源"), QStringLiteral("混合"), strTag, QString()};
    const RecordView rMain = recordViewForTile(v, tMain, lstRoutes, mapNode);
    CHECK(rMain.pFrame == pMain);                                                                       // 20261111 ZJH 相机格仍画相机的帧
    CHECK(overlayNodes(rMain) == (QStringList{QStringLiteral("卡尺相机"), QStringLiteral("杂项")}));   // 20261111 ZJH 盘路的图元不串进来
    const RecordView rDisk = recordViewForTile(v, tDisk, lstRoutes, mapNode);
    CHECK(rDisk.pFrame == pShell);                                                                      // 20261111 ZJH 读盘格画读盘外壳
    CHECK(overlayNodes(rDisk) == QStringList{QStringLiteral("卡尺盘")});
    CHECK(rDisk.nPartNo == 8);
    // 20261111 ZJH 经过显示出口：读盘格拿出口缩的那张，主格拿主帧缩图
    RecordView vOut = v;
    vOut.pFrame.reset();
    auto pRedMain = std::make_shared<DisplayImage>();
    auto pRedDisk = std::make_shared<DisplayImage>();
    vOut.pReduced = pRedMain;
    vOut.vecPeers.push_back(RecordView::PeerImage{strTag, nullptr, pRedDisk});
    CHECK(recordViewForTile(vOut, tMain, lstRoutes, mapNode).pReduced == pRedMain);
    CHECK(recordViewForTile(vOut, tDisk, lstRoutes, mapNode).pReduced == pRedDisk);
    // 20261111 ZJH 这一轮读盘没图（外壳没挂）：读盘格没图、相机格照常
    RecordView vNone = v;
    auto pMainNone = std::make_shared<abi::Frame>();
    pMainNone->strCamera = QStringLiteral("CamA");
    vNone.pFrame = pMainNone;
    const RecordView rNoneDisk = recordViewForTile(vNone, tDisk, lstRoutes, mapNode);
    CHECK_FALSE(rNoneDisk.pFrame);
    CHECK_FALSE(rNoneDisk.pReduced);
    CHECK(recordViewForTile(vNone, tMain, lstRoutes, mapNode).pFrame == vNone.pFrame);
}
