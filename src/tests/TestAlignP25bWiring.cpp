// 20261007 ZJH BetterVision 对位复刻 P2-5b：对位界面其余 P2 条目的组合根用例。
//
//   · 手动选点端口 ManualPickBroker：每个 BV 工位一个端口、界面号全进程唯一（两个引擎请求号相同不撞）、点在原图上按定位节点的取图变换换算（R-119 ④）、
//     引擎撤销收起提示条、迟到的回答被忽略、界面不在直接失败、没接界面当场放弃；经**真引擎**（FTGT 定位全失败 → 手动选点 → 回成功、点写进结果槽）；
//   · 品种动作（FPEP / FPCP）→ 定位模板跟着清 / 拷（applyAlignProductOp）：只动映射了的节点、同一节点只动一次、唯一的品种模板改写成没训练的占位（评审 m6）、缓冲正载着目的品种就重载；
//   · 评审 M1：手动选点的回答点在别的帧上（帧时刻对不上）拒收、按没选成；评审 m8：Gamma 容差不可传递（只借本帧自己变换过的位置）；
//   · 状态桥：FCPI / 品种动作投递到主线程、按到达顺序；FPEP / FPCP / FPRN 算「改了运行数据」（对位窗口品种页刷新）；
//   · 共用一台相机的三个以上位置：BV GetSameTransferPosIndex 在「本帧已自己变换过的任一位置」里找相同的（P2-4b 评审交来的待办，R-127）。
#include <doctest/doctest.h>

#include "AlignBridge.h"            // 被测：FCPI / 品种动作投递
#include "AlignConfig.h"            // 造 align 段
#include "AlignEngineTestSupport.h"  // 真引擎台架（AlignEngineRig、PLC 内存、假位置端口）
#include "AlignImport.h"            // 被测：alignTransferSources
#include "AlignProductOps.h"        // 被测：品种动作同步
#include "BvTemplateEdit.h"         // 品种模板读写
#include "BvTemplateWiring.h"       // 被测：bvPickToNodePoint；组合根钩子
#include "ManualPickBroker.h"       // 被测：手动选点端口
#include "PluginHost.h"             // 插件注册表
#include "Solution.h"               // 内存方案
#include "ToolRegistry.h"           // 注册表

#include <QCoreApplication>   // 推事件循环
#include <QElapsedTimer>      // 等待
#include <QJsonArray>         // 品种模板
#include <QJsonDocument>      // 紧凑 JSON
#include <QThread>            // 片刻
#include <string>             // INFO
#include <thread>             // 扮引擎线程
#include <vector>             // 收集

using namespace quartz::app;
using namespace quartz::ui;
namespace qa = quartz::align;
namespace qv = quartz::vision;
using quartz::test::AlignEngineRig;   // 20261007 ZJH 真引擎台架
using quartz::test::BvMemoryIo;       // 20261007 ZJH PLC 内存

namespace {

std::string s8(const QString& s) { return s.toStdString(); }   // 20261007 ZJH doctest 打印

// 20261007 ZJH 推事件循环直到条件成立（最多 nMaxMs）
bool pumpUntil(const std::function<bool()>& fn, int nMaxMs = 5000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMaxMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);   // 20261007 ZJH 跑投递过来的事件
        if (fn()) return true;
        QThread::msleep(1);
    }
    QCoreApplication::processEvents();
    return fn();
}

// 20261007 ZJH 一次引擎请求
qa::ManualPickRequest pickReq(quint64 nId, const QString& strStation, const QString& strNode) {
    qa::ManualPickRequest r;    // 20261007 ZJH 请求
    r.nRequestId = nId;         // 20261007 ZJH 引擎号
    r.strWorkstation = QStringLiteral("WS0");
    r.nMarkType = 0;            // 20261007 ZJH 目标
    r.nPosition = 0;
    r.strStation = strStation;
    r.strMarkNode = strNode;
    r.nProduct = 1;
    r.nImageWidth = 48;         // 20261007 ZJH 定位节点坐标系（转了 90°）
    r.nImageHeight = 64;
    r.nTimeoutMs = 60000;
    return r;                   // 20261007 ZJH 交回
}

// 20261007 ZJH 界面替身：收请求与撤销
struct UiSpy {
    std::vector<AlignManualPickPrompt> vecPrompts;   // 20261007 ZJH 收到的请求
    std::vector<quint64> vecWithdrawn;               // 20261007 ZJH 收到的撤销
    void attach(ManualPickBroker& b) {
        b.setUiSink([this](const AlignManualPickPrompt& p) { vecPrompts.push_back(p); }, [this](quint64 n) { vecWithdrawn.push_back(n); });
    }
};

qv::ToolRegistry& reg() {
    static qv::ToolRegistry s_registry;   // 20261007 ZJH 注册表（真插件）
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        qv::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261007 ZJH 一份区域模板（训练框不同以便区分）
QJsonObject tplOf(const QString& strRef, double r1) {
    QJsonObject o;
    o.insert("mode", "region");
    o.insert("refImage", strRef);
    o.insert("modelRoi", QJsonObject{{"r1", r1}, {"c1", 60}, {"r2", r1 + 100}, {"c2", 200}});
    return o;
}
QString compact(const QJsonObject& o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }

// 20261007 ZJH 品种动作的方案：工位 S1 的 BV 节点「目标」（品种 0 / 1 各一套）、节点「对象」（不分品种）、计算节点「别的」；
// WS0 位置 0 目标 → 目标、对象 → 对象，位置 1 目标 → 目标（同一节点映射两次：只动一次）、对象 → 别的
struct OpRig {
    qv::Solution sol;
    std::unique_ptr<BvTemplateEditor> pEd;
    QJsonObject oP0 = tplOf(QStringLiteral("a.png"), 50);
    QJsonObject oP1 = tplOf(QStringLiteral("b.png"), 70);

    explicit OpRig(bool bOnlyOneProduct = false) {
        qv::StationDef st;
        st.strName = QStringLiteral("S1");
        qv::FlowNode node;   // 20261007 ZJH 按品种的 BV 节点
        node.strName = QStringLiteral("目标");
        node.strType = bvRoughLocateType();
        const QVariantMap mTop = oP0.toVariantMap();
        for (auto it = mTop.cbegin(); it != mTop.cend(); ++it) node.params.set(it.key(), it.value());
        node.params.set(bvKeyProducts(), bOnlyOneProduct ? compact(QJsonObject{{"0", oP0}}) : compact(QJsonObject{{"0", oP0}, {"1", oP1}}));
        st.flow.nodes.push_back(node);
        qv::FlowNode flat;   // 20261007 ZJH 不分品种的 BV 节点
        flat.strName = QStringLiteral("对象");
        flat.strType = bvRoughLocateType();
        for (auto it = mTop.cbegin(); it != mTop.cend(); ++it) flat.params.set(it.key(), it.value());
        st.flow.nodes.push_back(flat);
        sol.stations.push_back(st);
        qa::AlignWorkstationConfig ws;
        ws.strName = QStringLiteral("WS0");
        ws.nPositionNum = 2;
        ws.comm.strChannel = QStringLiteral("plc");
        for (int k = 0; k < 2; ++k) {
            qa::AlignPositionConfig p;
            p.nIndex = k;
            p.strStation = QStringLiteral("S1");
            p.target.strNode = QStringLiteral("目标");
            p.object.strNode = QStringLiteral("对象");
            ws.vecPositions.push_back(p);
        }
        qa::AlignConfig cfg;
        cfg.vecWorkstations.push_back(ws);
        sol.align = cfg.toJson();
        pEd = std::make_unique<BvTemplateEditor>(sol, reg());
        pEd->setHooks(makeBvTemplateHooks(nullptr));
    }
    BvProductSets sets() const { return pEd->productSets(QStringLiteral("S1"), QStringLiteral("目标")); }
};

}  // namespace

// ============================================================================
// 20261007 ZJH 手动选点
// ============================================================================

TEST_CASE("P2-5b R-119 ④ 手动选点坐标：原图上的点按定位节点的旋转 / 镜像换到变换后坐标（像素中心口径）；不变换原样") {
    const QPointF ptRaw(10.0, 20.0);   // 20261007 ZJH 原图 64×48 上的点
    CHECK(bvPickToNodePoint(QVariantMap(), 64, 48, ptRaw) == ptRaw);                                         // 20261007 ZJH 没写参数：不变换
    CHECK(bvPickToNodePoint({{"rotation", "90"}}, 64, 48, ptRaw) == QPointF(20.0, 53.0));                    // 20261007 ZJH 90° 逆时针：(x, y) → (y, W−1−x)
    CHECK(bvPickToNodePoint({{"mirror", "h"}}, 64, 48, ptRaw) == QPointF(53.0, 20.0));                       // 20261007 ZJH 水平镜像：x → W−1−x
    CHECK(bvPickToNodePoint({{"rotation", "180"}}, 64, 48, ptRaw) == QPointF(53.0, 27.0));                   // 20261007 ZJH 180°
    CHECK(bvPickToNodePoint({{"gamma", 0.5}, {"preProcess", true}}, 64, 48, ptRaw) == ptRaw);                // 20261007 ZJH Gamma / 形态学不动几何
    CHECK(bvPickToNodePoint({{"rotation", "90"}}, 0, 0, ptRaw) == ptRaw);                                    // 20261007 ZJH 图幅不明：原样
}

TEST_CASE("P2-5b S-HSK-12 QU-10 手动选点端口：请求投到界面（全进程唯一号）、等着时 Pending、确认后按取图变换换算交给引擎并销账；"
          "两个工位引擎号相同不撞；撤销收起提示条、迟到的回答忽略；界面不在直接失败；没接界面当场放弃") {
    ManualPickBroker broker;
    UiSpy ui;
    ui.attach(broker);
    broker.setAvailable(true);
    // 20261007 ZJH 换算：节点转了 90°
    broker.setPointMapper([](const QString& strStation, const QString& strNode, int nW, int nH, const QPointF& pt) {
        CHECK(strStation == QStringLiteral("S0"));
        CHECK(strNode == QStringLiteral("T"));
        return bvPickToNodePoint({{"rotation", "90"}}, nW, nH, pt);
    });
    qa::IManualPickPort* p0 = broker.portFor(QStringLiteral("WS0"));
    qa::IManualPickPort* p1 = broker.portFor(QStringLiteral("WS1"));
    CHECK(p0 == broker.portFor(QStringLiteral("WS0")));     // 20261007 ZJH 同一个工位同一个端口
    QString strErr;
    REQUIRE(p0->beginPick(pickReq(1, QStringLiteral("S0"), QStringLiteral("T")), &strErr));
    REQUIRE(p1->beginPick(pickReq(1, QStringLiteral("S0"), QStringLiteral("T")), &strErr));   // 20261007 ZJH 另一个引擎同号
    REQUIRE(pumpUntil([&] { return ui.vecPrompts.size() == 2; }));
    CHECK(ui.vecPrompts[0].nId != ui.vecPrompts[1].nId);    // 20261007 ZJH 界面号不撞
    CHECK(ui.vecPrompts[0].strWorkstation == QStringLiteral("WS0"));
    CHECK(ui.vecPrompts[1].strWorkstation == QStringLiteral("WS1"));
    CHECK(ui.vecPrompts[0].nProduct == 1);
    CHECK(ui.vecPrompts[0].nTimeoutMs == 60000);
    CHECK(ui.vecPrompts[0].strStation == QStringLiteral("S0"));
    qa::ManualPickResult res;
    CHECK(p0->pollPick(1, &res) == qa::ManualPickState::Pending);
    CHECK(broker.pendingCount() == 2);
    // 20261007 ZJH 回答 WS1 的那一次（放弃）：WS0 的照旧等
    AlignManualPickAnswer aCancel;
    aCancel.nId = ui.vecPrompts[1].nId;
    broker.answer(aCancel);
    CHECK(p0->pollPick(1, &res) == qa::ManualPickState::Pending);
    CHECK(p1->pollPick(1, &res) == qa::ManualPickState::Cancelled);
    // 20261007 ZJH 回答 WS0：原图 64×48 上点 (10, 20) → 节点坐标 (20, 53)
    AlignManualPickAnswer a;
    a.nId = ui.vecPrompts[0].nId;
    a.bPicked = true;
    a.dX = 10.0;
    a.dY = 20.0;
    a.nFrameWidth = 64;
    a.nFrameHeight = 48;
    broker.answer(a);
    REQUIRE(p0->pollPick(1, &res) == qa::ManualPickState::Picked);
    CHECK(res.dX == 20.0);
    CHECK(res.dY == 53.0);
    CHECK(res.dAngleDeg == 0.0);
    CHECK(p0->pollPick(1, &res) == qa::ManualPickState::Cancelled);   // 20261007 ZJH 取走即销账：再查按不认识
    CHECK(broker.pendingCount() == 0);
    // 20261007 ZJH 撤销：界面收到撤销、之后的回答被忽略
    REQUIRE(p0->beginPick(pickReq(2, QStringLiteral("S0"), QStringLiteral("T")), &strErr));
    REQUIRE(pumpUntil([&] { return ui.vecPrompts.size() == 3; }));
    p0->cancelPick(2);
    REQUIRE(pumpUntil([&] { return !ui.vecWithdrawn.empty(); }));
    CHECK(ui.vecWithdrawn.back() == ui.vecPrompts[2].nId);
    AlignManualPickAnswer aLate = a;
    aLate.nId = ui.vecPrompts[2].nId;
    broker.answer(aLate);                                    // 20261007 ZJH 迟到的回答
    CHECK(broker.pendingCount() == 0);
    CHECK(p0->pollPick(2, &res) == qa::ManualPickState::Cancelled);
    // 20261007 ZJH 界面不在：直接失败、说原因
    broker.setAvailable(false);
    strErr.clear();
    CHECK_FALSE(p0->beginPick(pickReq(3, QStringLiteral("S0"), QStringLiteral("T")), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    // 20261007 ZJH 界面在、但没接入口：当场放弃
    ManualPickBroker bare;
    bare.setAvailable(true);
    qa::IManualPickPort* pBare = bare.portFor(QStringLiteral("WS0"));
    REQUIRE(pBare->beginPick(pickReq(1, QStringLiteral("S0"), QStringLiteral("T")), &strErr));
    REQUIRE(pumpUntil([&] { return pBare->pollPick(1, &res) != qa::ManualPickState::Pending; }));
}

TEST_CASE("P2-5b 评审 M1 手动选点端口核对帧时刻：回答点在别的帧上（时刻与请求的失败那一帧不同）→ 拒收、按没选成；同一帧照收；请求不知道帧时刻不核") {
    ManualPickBroker broker;
    UiSpy ui;
    ui.attach(broker);
    broker.setAvailable(true);
    qa::IManualPickPort* p0 = broker.portFor(QStringLiteral("WS0"));
    QString strErr;
    qa::ManualPickRequest r1 = pickReq(1, QStringLiteral("S0"), QStringLiteral("T"));
    r1.nFrameTsUs = 777;                                       // 20261007 ZJH 失败那一帧
    qa::ManualPickRequest r2 = pickReq(2, QStringLiteral("S0"), QStringLiteral("T"));
    r2.nFrameTsUs = 777;
    qa::ManualPickRequest r3 = pickReq(3, QStringLiteral("S0"), QStringLiteral("T"));   // 20261007 ZJH 不知道帧时刻（0）
    REQUIRE(p0->beginPick(r1, &strErr));
    REQUIRE(p0->beginPick(r2, &strErr));
    REQUIRE(p0->beginPick(r3, &strErr));
    REQUIRE(pumpUntil([&] { return ui.vecPrompts.size() == 3; }));
    CHECK(ui.vecPrompts[0].nFrameTsUs == 777);                 // 20261007 ZJH 提示条拿得到失败那一帧
    AlignManualPickAnswer a;
    a.bPicked = true;
    a.dX = 10.0;
    a.dY = 20.0;
    a.nFrameWidth = 64;
    a.nFrameHeight = 48;
    a.nId = ui.vecPrompts[0].nId;
    a.nFrameTsUs = 778;                                        // 20261007 ZJH 点在别的帧上（上一件 / 下一件）
    broker.answer(a);
    qa::ManualPickResult res;
    CHECK(p0->pollPick(1, &res) == qa::ManualPickState::Cancelled);   // 20261007 ZJH 拒收：按没选成，绝不按成功回 PLC
    a.nId = ui.vecPrompts[1].nId;
    a.nFrameTsUs = 777;                                        // 20261007 ZJH 点在失败那一帧上
    broker.answer(a);
    CHECK(p0->pollPick(2, &res) == qa::ManualPickState::Picked);
    a.nId = ui.vecPrompts[2].nId;
    a.nFrameTsUs = 123;                                        // 20261007 ZJH 请求不知道帧时刻：不核
    broker.answer(a);
    CHECK(p0->pollPick(3, &res) == qa::ManualPickState::Picked);
}

TEST_CASE("P2-5b S-HSK-12 04 §4.6 手动选点经真引擎：FTGT 两个位置都定位失败 → 逐个请界面点（界面号与工位、节点对得上）→ 点在原图上、按节点转 90° 换算后写进结果槽，"
          "按成功回 [20, 0]") {
    ManualPickBroker broker;                     // 20261007 ZJH 先建后毁（台架先析构、先停引擎）
    UiSpy ui;
    ui.attach(broker);
    broker.setAvailable(true);
    broker.setPointMapper([](const QString&, const QString&, int nW, int nH, const QPointF& pt) {
        return bvPickToNodePoint({{"rotation", "90"}}, nW, nH, pt);   // 20261007 ZJH 节点转了 90°
    });
    AlignEngineRig rig;
    rig.ws.options.bManualAfTarSearchFail = true;   // 20261007 ZJH 目标定位失败弹手动选点
    REQUIRE(rig.prepareStore());
    rig.engine = std::make_unique<qa::AlignEngine>(rig.ws, rig.sys, &rig.io, &rig.port, rig.store.get(), rig.opts);
    rig.engine->setManualPickPort(broker.portFor(QStringLiteral("WS0")));
    QString strErr;
    REQUIRE_MESSAGE(rig.engine->start(&strErr), s8(strErr));
    rig.port.setFailSearches(10);                // 20261007 ZJH 定位全失败
    const quint64 nBefore = rig.engine->status().nCommandCount;
    rig.io.with([](BvMemoryIo& m) {
        m.pokeDwords(AlignEngineRig::kB + 50, {0, 0, 0, 0, 0});
        m.pokeDwords(AlignEngineRig::kB, {1, 20, 5, 0, 0, 0, 0});   // 20261007 ZJH PLC 发 FTGT（不等回复）
        return 0;
    });
    // 20261007 ZJH 界面逐个点：原图 2448×2048 上点 (100 + k, 200 + k)
    for (int k = 0; k < 2; ++k) {
        REQUIRE(pumpUntil([&] { return static_cast<int>(ui.vecPrompts.size()) == k + 1; }));
        const AlignManualPickPrompt& p = ui.vecPrompts[static_cast<std::size_t>(k)];
        CHECK(p.nPosition == k);
        CHECK(p.strStation == QStringLiteral("S%1").arg(k));
        CHECK(p.strNode == QStringLiteral("T"));
        AlignManualPickAnswer a;
        a.nId = p.nId;
        a.bPicked = true;
        a.dX = 100.0 + k;
        a.dY = 200.0 + k;
        a.nFrameWidth = 2448;
        a.nFrameHeight = 2048;
        a.nFrameTsUs = p.nFrameTsUs;   // 20261007 ZJH 评审 M1：点在定位失败的那一帧上（运行画面按这一帧放行确认）
        broker.answer(a);
    }
    REQUIRE(pumpUntil([&] { return rig.engine->status().nCommandCount > nBefore; }, 8000));
    const qa::AlignEngineStatus s = rig.engine->status();
    INFO(s8(s.strLastError));
    CHECK(s.nLastResultCode == 0);               // 20261007 ZJH 选成按成功回
    REQUIRE(s.vecTarget.size() == 2);
    CHECK(s.vecTarget[0].bValid);
    CHECK(s.vecTarget[0].dX == 200.0);           // 20261007 ZJH (100, 200) 转 90° → (200, 2447 − 100)
    CHECK(s.vecTarget[0].dY == 2347.0);
    CHECK(s.vecTarget[1].dX == 201.0);
    CHECK(s.vecTarget[1].dY == 2346.0);
}

// ============================================================================
// 20261007 ZJH 品种动作
// ============================================================================

TEST_CASE("P2-5b 03 §2.39 FPCP 复制品种：映射了的按品种 BV 节点里品种 2 换成品种 0 的整套模板（同一节点映射两次只动一次）；不分品种的节点不动并说明") {
    OpRig rig;
    AlignProductOpOutcome out;
    REQUIRE(applyAlignProductOp(*rig.pEd, rig.sol.align, QStringLiteral("WS0"), 1, 0, 2, &out));
    INFO(s8(out.lstNotes.join(QLatin1Char('\n'))));
    CHECK(out.nNodesChanged == 1);
    const BvProductSets sets = rig.sets();
    REQUIRE(sets.contains(2));
    CHECK(sets.value(2) == sets.value(0));                       // 20261007 ZJH 整套拷（训练图同一份文件）
    CHECK(sets.value(1) == rig.oP1);                             // 20261007 ZJH 别的品种不动
    CHECK(out.lstNotes.join(QLatin1Char('\n')).contains(QStringLiteral("对象")));   // 20261007 ZJH 不分品种的节点点名说明
    // 20261007 ZJH 别的 BV 工位的事件：一个都不动
    AlignProductOpOutcome out2;
    REQUIRE(applyAlignProductOp(*rig.pEd, rig.sol.align, QStringLiteral("WS9"), 1, 0, 1, &out2));
    CHECK(out2.nNodesChanged == 0);
    CHECK(rig.sets().value(1) == rig.oP1);
}

TEST_CASE("P2-5b 03 §2.39 FPEP 清空品种：删掉该品种的整套模板；它是唯一的品种模板时写一份没训练的占位（评审 m6：节点仍按品种、该品种报未训练，同 BV）并说明") {
    {
        OpRig rig;
        AlignProductOpOutcome out;
        REQUIRE(applyAlignProductOp(*rig.pEd, rig.sol.align, QStringLiteral("WS0"), 0, -1, 1, &out));
        CHECK(out.nNodesChanged == 1);
        CHECK_FALSE(rig.sets().contains(1));
        CHECK(rig.sets().contains(0));
    }
    {
        OpRig rig(true);                                         // 20261007 ZJH 只有品种 0 的模板
        AlignProductOpOutcome out;
        REQUIRE(applyAlignProductOp(*rig.pEd, rig.sol.align, QStringLiteral("WS0"), 0, -1, 0, &out));
        INFO(s8(out.lstNotes.join(QLatin1Char('\n'))));
        CHECK(out.nNodesChanged == 1);                           // 20261007 ZJH 评审 m6：改了（写了占位）
        CHECK(rig.pEd->perProduct(QStringLiteral("S1"), QStringLiteral("目标")));   // 20261007 ZJH 节点仍按品种（没退回不分品种）
        REQUIRE(rig.sets().contains(0));                         // 20261007 ZJH 品种 0 有条目……
        CHECK(rig.sets().value(0).value(QStringLiteral("refImage")).toString().isEmpty());   // 20261007 ZJH ……但没有训练图 = 未训练
        CHECK_FALSE(rig.sets().value(0).contains(QStringLiteral("candidates")));             // 20261007 ZJH 候补一并清掉
        CHECK(rig.sets().value(0).value(QStringLiteral("mode")).toString() == QStringLiteral("region"));   // 20261007 ZJH 定位方式沿用（这个位置用的是什么工具）
        CHECK(out.lstNotes.join(QLatin1Char('\n')).contains(QStringLiteral("未训练")));
    }
    {
        // 20261007 ZJH 复制一个没有模板的品种（BV 拷空目录）→ 目的品种的模板也删掉
        OpRig rig;
        AlignProductOpOutcome out;
        REQUIRE(applyAlignProductOp(*rig.pEd, rig.sol.align, QStringLiteral("WS0"), 1, 5, 1, &out));
        CHECK(out.nNodesChanged == 1);
        CHECK_FALSE(rig.sets().contains(1));
    }
}

TEST_CASE("P2-5b FPCP 复制到缓冲正载着的品种：先写回缓冲手上的改动，复制后缓冲按目的品种的新内容重载（别让旧缓冲在下次写回时盖掉复制来的模板）") {
    OpRig rig;
    QString strErr;
    REQUIRE_MESSAGE(rig.pEd->selectTarget(QStringLiteral("S1"), QStringLiteral("目标"), BvSlotRef{1, 0}, &strErr), s8(strErr));   // 20261007 ZJH 缓冲载入品种 1
    AlignProductOpOutcome out;
    REQUIRE(applyAlignProductOp(*rig.pEd, rig.sol.align, QStringLiteral("WS0"), 1, 0, 1, &out));
    CHECK(rig.sets().value(1) == rig.sets().value(0));
    // 20261007 ZJH 缓冲（顶层 modelRoi）现在是品种 0 的训练框（r1 = 50），记账仍是品种 1
    const QVariantMap roi = rig.pEd->flatTemplate(QStringLiteral("S1"), QStringLiteral("目标")).value(QStringLiteral("modelRoi")).toMap();
    CHECK(roi.value(QStringLiteral("r1")).toDouble() == 50.0);
    CHECK(rig.pEd->recordedTarget(QStringLiteral("S1"), QStringLiteral("目标")) == BvSlotRef{1, 0});
}

// ============================================================================
// 20261007 ZJH 状态桥
// ============================================================================

TEST_CASE("P2 收口 M4 D-214 取图变换是位置级的：改一个定位节点的变换键同步到同一位置工位里登记的其余 BV 节点（批量写）；不是变换键、没映射的节点不动；"
          "m1：取图变换生效时模板设置窗口锁训练 / 掩模（不分品种也锁）") {
    OpRig rig;                                                                       // 20261007 ZJH S1：目标（分品种）、对象（不分品种），WS0 两个位置都映射
    qv::FlowNode lone;                                                               // 20261007 ZJH 没映射在对位配置里的 BV 节点
    lone.strName = QStringLiteral("闲置");
    lone.strType = bvRoughLocateType();
    rig.sol.stations[0].flow.nodes.push_back(lone);
    const QString strSt = QStringLiteral("S1");
    QString strErr;
    // 20261007 ZJH 改前：取图变换不生效，不分品种的「对象」节点训练不锁
    CHECK(rig.pEd->setupWindowLockReason(strSt, QStringLiteral("对象"), QStringLiteral("train")).isEmpty());
    // ---- 20261007 ZJH ① 目标节点转 90°：同步到对象节点（闲置节点没映射，不动）----
    REQUIRE_MESSAGE(rig.sol.setParam(strSt, QStringLiteral("目标"), QStringLiteral("rotation"), QStringLiteral("90"), reg(), &strErr), s8(strErr));
    QStringList lstSynced;
    REQUIRE_MESSAGE(rig.pEd->syncTransfer(strSt, QStringLiteral("目标"), QStringLiteral("rotation"), &lstSynced, &strErr), s8(strErr));
    CHECK(lstSynced == QStringList{QStringLiteral("对象")});
    const qv::FlowNode* pObj = rig.sol.station(strSt)->flow.node(QStringLiteral("对象"));
    REQUIRE(pObj != nullptr);
    CHECK(pObj->params.value(QStringLiteral("rotation")).toString() == QStringLiteral("90"));
    CHECK_FALSE(rig.sol.station(strSt)->flow.node(QStringLiteral("闲置"))->params.contains(QStringLiteral("rotation")));
    // 20261007 ZJH 再同步一次：已经一样，不写
    REQUIRE(rig.pEd->syncTransfer(strSt, QStringLiteral("目标"), QStringLiteral("rotation"), &lstSynced, &strErr));
    CHECK(lstSynced.isEmpty());
    // ---- 20261007 ZJH ② 键给空（整体刷新）：八个键都看——对象节点改了镜像，目标节点跟上 ----
    REQUIRE(rig.sol.setParam(strSt, QStringLiteral("对象"), QStringLiteral("mirror"), QStringLiteral("h"), reg(), &strErr));
    REQUIRE(rig.pEd->syncTransfer(strSt, QStringLiteral("对象"), QString(), &lstSynced, &strErr));
    CHECK(lstSynced == QStringList{QStringLiteral("目标")});
    CHECK(rig.sol.station(strSt)->flow.node(QStringLiteral("目标"))->params.value(QStringLiteral("mirror")).toString() == QStringLiteral("h"));
    // ---- 20261007 ZJH ③ 不是变换键 / 没映射的节点：什么都不做 ----
    REQUIRE(rig.pEd->syncTransfer(strSt, QStringLiteral("目标"), QStringLiteral("acceptScore"), &lstSynced, &strErr));
    CHECK(lstSynced.isEmpty());
    REQUIRE(rig.sol.setParam(strSt, QStringLiteral("闲置"), QStringLiteral("rotation"), QStringLiteral("270"), reg(), &strErr));
    REQUIRE(rig.pEd->syncTransfer(strSt, QStringLiteral("闲置"), QStringLiteral("rotation"), &lstSynced, &strErr));
    CHECK(lstSynced.isEmpty());
    CHECK(pObj->params.value(QStringLiteral("rotation")).toString() == QStringLiteral("90"));
    // ---- 20261007 ZJH ④ m1：变换生效后不分品种的节点训练 / 掩模也锁，提示去「BV 模板」条；别的键照常 ----
    const QString strLock = rig.pEd->setupWindowLockReason(strSt, QStringLiteral("对象"), QStringLiteral("train"));
    CHECK(strLock.contains(QStringLiteral("BV 模板")));
    CHECK_FALSE(rig.pEd->setupWindowLockReason(strSt, QStringLiteral("对象"), QStringLiteral("editMask")).isEmpty());
    CHECK_FALSE(rig.pEd->setupWindowLockReason(strSt, QStringLiteral("对象"), QStringLiteral("maskFile")).isEmpty());
    CHECK(rig.pEd->setupWindowLockReason(strSt, QStringLiteral("对象"), QStringLiteral("acceptScore")).isEmpty());
}

TEST_CASE("P2-5b 状态桥：FCPI 与品种动作从引擎线程投递到主线程、按到达顺序发信号；FPEP / FPCP / FPRN 算改了运行数据") {
    AlignBridge bridge;
    std::vector<QString> vecSeen;   // 20261007 ZJH 主线程收到的（按顺序）
    QObject::connect(&bridge, &AlignBridge::displaySwitchRequested, [&](const QString& ws, int n) { vecSeen.push_back(QStringLiteral("D %1 %2").arg(ws).arg(n)); });
    QObject::connect(&bridge, &AlignBridge::productOpRequested, [&](const QString& ws, int nOp, int nSrc, int nDst) {
        vecSeen.push_back(QStringLiteral("P %1 %2 %3 %4").arg(ws).arg(nOp).arg(nSrc).arg(nDst));
    });
    std::thread th([&] {   // 20261007 ZJH 扮引擎线程
        bridge.postProductOp(QStringLiteral("WS0"), 0, -1, 2);
        bridge.postDisplaySwitch(QStringLiteral("WS0"), 1);
        bridge.postProductOp(QStringLiteral("WS0"), 1, 0, 2);
    });
    th.join();
    CHECK(vecSeen.empty());                                           // 20261007 ZJH 投递：还没在主线程跑
    REQUIRE(pumpUntil([&] { return vecSeen.size() == 3; }));
    CHECK(vecSeen[0] == QStringLiteral("P WS0 0 -1 2"));
    CHECK(vecSeen[1] == QStringLiteral("D WS0 1"));
    CHECK(vecSeen[2] == QStringLiteral("P WS0 1 0 2"));
    CHECK(AlignBridge::isDataCommand(QStringLiteral("FPEP")));
    CHECK(AlignBridge::isDataCommand(QStringLiteral("FPCP")));
    CHECK(AlignBridge::isDataCommand(QStringLiteral("FPRN")));
    CHECK_FALSE(AlignBridge::isDataCommand(QStringLiteral("FCPI")));
}

// ============================================================================
// 20261007 ZJH 共用一台相机的三个以上位置（R-127）
// ============================================================================

TEST_CASE("P2-5b R-127 GetSameTransferPosIndex：三个以上位置共用一台相机——开了切曝光时在「本帧已自己变换过的任一位置」里按位置号升序找相同的；"
          "没开切曝光一律用第一个位置的；别的相机各算各的") {
    // 20261007 ZJH 位置 0 / 1 / 2 / 3 共用相机 0；位置 4 用相机 1。位置 1 与 0 的 Gamma 不同（自己变换）；位置 2 与 1 相同、与 0 不同；位置 3 与 0 相同
    QVector<AlignPosTransferKey> vec(5);
    for (int k = 0; k < 5; ++k) {
        vec[k].nPos = k;
        vec[k].nCam = k == 4 ? 1 : 0;
    }
    vec[1].bGammaOn = true;
    vec[1].dGamma = 0.8;
    vec[2].bGammaOn = true;
    vec[2].dGamma = 0.8005;            // 20261007 ZJH |Δγ| ≤ 0.001 算相同
    vec[4].arrPreRaw = {1, 2, 0, 1, 1};   // 20261007 ZJH 别的相机：自己是第一个
    const QHash<int, AlignTransferSource> on = alignTransferSources(vec, true);
    REQUIRE(on.size() == 5);
    CHECK(on.value(0).nSource == 0);   // 20261007 ZJH 第一个自己变换
    CHECK(on.value(1).nSource == 1);   // 20261007 ZJH 与 0 不同：自己变换
    CHECK(on.value(2).nSource == 1);   // 20261007 ZJH 与 0 不同、与 1 相同：用 1 的（「任一已自己变换的位置」这一支）
    CHECK(on.value(2).bByShutter);
    CHECK(on.value(3).nSource == 0);   // 20261007 ZJH 与 0 相同：用 0 的（升序取第一个）
    CHECK(on.value(4).nSource == 4);   // 20261007 ZJH 别的相机
    const QHash<int, AlignTransferSource> off = alignTransferSources(vec, false);
    CHECK(off.value(1).nSource == 0);  // 20261007 ZJH 没开切曝光：一律第一个
    CHECK(off.value(2).nSource == 0);
    CHECK_FALSE(off.value(2).bByShutter);
    CHECK(off.value(4).nSource == 4);
    // 20261007 ZJH 预处理原值逐项比：没开预处理时处理方式不同也算不同
    AlignPosTransferKey a;
    AlignPosTransferKey b;
    b.arrPreRaw = {0, 5, 0, 1, 1};
    CHECK_FALSE(alignCamTransferSame(a, b));
    CHECK(alignCamTransferSame(a, AlignPosTransferKey()));
    b = AlignPosTransferKey();
    b.bGammaOn = true;                 // 20261007 ZJH 一开一关：不同
    CHECK_FALSE(alignCamTransferSame(a, b));
}

TEST_CASE("P2-5b 评审 m8 R-127 Gamma 容差不可传递：同相机 γ 0.8 / 0.8009 / 0.8018——位置 1 用位置 0 的（差 0.0009）；位置 2 与位置 0 差 0.0018、"
          "与位置 1 差 0.0009 但位置 1 本帧没自己变换过（BV 只在 vbPosIndexUpdateImage 里找）→ 自己变换") {
    QVector<AlignPosTransferKey> vec(3);
    const double arrGamma[3] = {0.8, 0.8009, 0.8018};   // 20261007 ZJH 相邻差 0.0009（≤ 0.001），首尾差 0.0018
    for (int k = 0; k < 3; ++k) {
        vec[k].nPos = k;
        vec[k].nCam = 0;               // 20261007 ZJH 同一台相机
        vec[k].bGammaOn = true;
        vec[k].dGamma = arrGamma[k];
    }
    CHECK(alignCamTransferSame(vec[0], vec[1]));          // 20261007 ZJH 0 ≈ 1
    CHECK(alignCamTransferSame(vec[1], vec[2]));          // 20261007 ZJH 1 ≈ 2
    CHECK_FALSE(alignCamTransferSame(vec[0], vec[2]));    // 20261007 ZJH 0 ≉ 2（容差不可传递）
    const QHash<int, AlignTransferSource> on = alignTransferSources(vec, true);
    REQUIRE(on.size() == 3);
    CHECK(on.value(0).nSource == 0);                      // 20261007 ZJH 第一个自己变换
    CHECK(on.value(1).nSource == 0);                      // 20261007 ZJH 用位置 0 的
    CHECK(on.value(1).bByShutter);
    CHECK(on.value(2).nSource == 2);                      // 20261007 ZJH 不借位置 1（它自己是借来的）→ 自己变换
    CHECK_FALSE(on.value(2).bByShutter);
}
