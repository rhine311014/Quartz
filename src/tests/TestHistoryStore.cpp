// 20260915 ZJH M3-T4：历史台账——环形上限、最新在前、NG 过滤（被停止的不算 NG）、按工位+序号找回、
// 缩略图策略（NG 一定做且留大图；OK 按工位节流；回看大图只留最近 N 张）、绝不持帧（入账后帧的引用计数不变）
#include <doctest/doctest.h>
#include "HistoryStore.h"
#include <HalconCpp.h>
#include <QSignalSpy>
#include <QSize>
using namespace quartz::ui;

namespace {
quartz::abi::FramePtr makeFrame(quint64 nPartNo) {
    auto pFrame = std::make_shared<quartz::abi::Frame>();
    pFrame->nPartNo = nPartNo;
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    return pFrame;
}
RecordView rec(const QString& strStation, quint64 nSeq, bool bOk, const quartz::abi::FramePtr& pFrame = {}) {
    RecordView v; v.strStation = strStation; v.nRunSeq = nSeq; v.bOk = bOk; v.pFrame = pFrame; v.nLatencyUs = 1500; return v;
}
}   // namespace

TEST_CASE("HistoryStore: 环形上限、最新在前、NG 过滤、找回、清空") {
    HistoryStore s(3, 50);
    QSignalSpy spy(&s, &HistoryStore::changed);
    s.onRecord(rec("A", 1, true));
    s.onRecord(rec("A", 2, false));
    RecordView aborted = rec("A", 3, false); aborted.bAborted = true;
    s.onRecord(aborted);
    CHECK(spy.count() == 3);
    CHECK(s.size() == 3);
    REQUIRE(s.entries().size() == 3);
    CHECK(s.entries()[0].nRunSeq == 3);   // 最新在前
    CHECK(s.entries()[0].bAborted);
    REQUIRE(s.ngEntries().size() == 1);   // 被停止的不算 NG
    CHECK(s.ngEntries()[0].nRunSeq == 2);
    s.onRecord(rec("A", 4, true));
    CHECK(s.size() == 3);                 // 上限 3：序号 1 被丢
    CHECK(s.find("A", 1) == nullptr);
    REQUIRE(s.find("A", 2));
    CHECK(s.find("A", 2)->nLatencyUs == 1500);
    CHECK(s.find("B", 2) == nullptr);     // 工位不同不算
    s.clear();
    CHECK(s.size() == 0);
}

TEST_CASE("HistoryStore: 缩略图策略——NG 一定做且留大图，OK 按工位节流，大图只留最近 N 张，绝不持帧") {
    HistoryStore s(200, 1);   // 只留 1 张回看大图
    qint64 nNow = 1000;
    s.setClock([&nNow] { return nNow; });
    int nCalls = 0;
    s.setThumbnailFn([&nCalls](const HalconCpp::HImage& ho, int nSide) {
        ++nCalls;
        Hlong w = 0, h = 0; ho.GetImageSize(&w, &h);
        return QImage(nSide, nSide * static_cast<int>(h) / static_cast<int>(w), QImage::Format_Grayscale8);
    });
    s.setOkThumbIntervalMs(500);
    quartz::abi::FramePtr pFrame = makeFrame(77);
    const long nUseBefore = pFrame.use_count();
    s.onRecord(rec("A", 1, true, pFrame));    // OK：第一张做
    CHECK(nCalls == 1);
    CHECK_FALSE(s.entries()[0].imgThumb.isNull());
    CHECK(s.entries()[0].nPartNo == 77);
    CHECK(pFrame.use_count() == nUseBefore);   // 入账不持帧
    nNow += 100;
    s.onRecord(rec("A", 2, true, pFrame));    // 100 ms 内的 OK：节流，不做
    CHECK(nCalls == 1);
    CHECK(s.entries()[0].imgThumb.isNull());
    nNow += 100;
    s.onRecord(rec("B", 3, true, pFrame));    // 别的工位各自节流：做
    CHECK(nCalls == 2);
    nNow += 100;
    s.onRecord(rec("A", 4, false, pFrame));   // NG：一定做（大图一次，缩略图由大图缩）
    CHECK(nCalls == 3);
    CHECK_FALSE(s.entries()[0].imgPreview.isNull());
    CHECK_FALSE(s.entries()[0].imgThumb.isNull());
    CHECK(s.entries()[0].imgThumb.width() <= 160);
    nNow += 100;
    s.onRecord(rec("A", 5, false, pFrame));   // 第二张 NG：大图只留最近 1 张 → 序号 4 的大图被放掉，缩略图留着
    REQUIRE(s.find("A", 4));
    CHECK(s.find("A", 4)->imgPreview.isNull());
    CHECK_FALSE(s.find("A", 4)->imgThumb.isNull());
    CHECK_FALSE(s.find("A", 5)->imgPreview.isNull());
    nNow += 1000;
    s.onRecord(rec("A", 6, true, pFrame));    // 隔了 1 s 的 OK：再做
    CHECK(nCalls == 5);
    // 没带像素的记录：没有图，也不调缩略图函数
    s.onRecord(rec("A", 7, false));
    CHECK(nCalls == 5);
    CHECK(s.entries()[0].imgThumb.isNull());
}

// ============================================================================
// 20261111 ZJH 多路存图 步 3：多路工位（多相机 / 多图像源）的历史条目带各路缩略图 / 回看大图；列表缩略图仍是主路；单路记录与老版一致；200 件上限与回看大图张数上限照样生效
// ============================================================================
namespace {

// 20261111 ZJH 造一帧 nW × nH 的图（图幅用来在缩略图里区分是哪一路）
std::shared_ptr<quartz::abi::Frame> makeSizedFrame(const QString& strTag, int nW, int nH) {
    auto pFrame = std::make_shared<quartz::abi::Frame>();   // 20261111 ZJH 一帧
    pFrame->strCamera = strTag;                             // 20261111 ZJH 路标签
    pFrame->hoImage.GenImageConst("byte", nW, nH);          // 20261111 ZJH 图
    return pFrame;
}

// 20261111 ZJH 缩图函数：交回与源图同图幅的灰度图，灰度 = 图宽（便于从缩略图认出它来自哪一路）
QImage sizeTaggedThumb(const HalconCpp::HImage& ho, int) {
    Hlong nW = 0, nH = 0;   // 20261111 ZJH 源图图幅
    ho.GetImageSize(&nW, &nH);
    QImage img(static_cast<int>(nW), static_cast<int>(nH), QImage::Format_Grayscale8);   // 20261111 ZJH 同图幅
    img.fill(static_cast<int>(nW) % 256);   // 20261111 ZJH 灰度写成图宽
    return img;
}

// 20261111 ZJH 造多路记录：主帧 64×48，同组帧挂在 pFrame->vecPeers（80×60、96×72）
RecordView multiRec(const QString& strStation, quint64 nSeq, bool bOk) {
    auto pMain = makeSizedFrame(QStringLiteral("@route/甲"), 64, 48);   // 20261111 ZJH 第一路（主帧）
    pMain->vecPeers.push_back(makeSizedFrame(QStringLiteral("@route/乙"), 80, 60));    // 20261111 ZJH 第二路
    pMain->vecPeers.push_back(makeSizedFrame(QStringLiteral("@route/丙"), 96, 72));    // 20261111 ZJH 第三路
    return rec(strStation, nSeq, bOk, pMain);   // 20261111 ZJH 记录
}

// 20261111 ZJH 拆分函数（同 RunWindow 里装的那个的形状）：多路工位按「主帧 + 同组帧」拆成三路；其余工位交空（单路）
HistoryStore::RouteSplitFn threeRouteSplitter() {
    return [](const RecordView& v) {
        QVector<HistoryRouteSource> out;   // 20261111 ZJH 各路
        if (v.strStation != QStringLiteral("多路") || !v.pFrame) return out;   // 20261111 ZJH 不是多路工位：单路
        const QStringList lstLabels = {QStringLiteral("甲"), QStringLiteral("乙"), QStringLiteral("丙")};   // 20261111 ZJH 路名
        for (int i = 0; i < 3; ++i) {   // 20261111 ZJH 逐路拆
            RecordView rv = v;   // 20261111 ZJH 这一路的记录视图：换成这一路的帧
            rv.pFrame = i == 0 ? v.pFrame : v.pFrame->vecPeers[static_cast<size_t>(i) - 1];
            out.push_back(HistoryRouteSource{lstLabels.at(i), rv});
        }
        return out;
    };
}

}

TEST_CASE("HistoryStore multi-route: an NG part of a multi-route station keeps a thumbnail and a preview per route (distinguishable by size and gray), the main-route fields stay the first route's, and each route's image is made once") {
    HistoryStore s(200, 50);
    s.setRouteSplitter(threeRouteSplitter());
    int nCalls = 0;   // 20261111 ZJH 缩图函数调了几次
    s.setThumbnailFn([&nCalls](const HalconCpp::HImage& ho, int nSide) { ++nCalls; return sizeTaggedThumb(ho, nSide); });
    s.onRecord(multiRec(QStringLiteral("多路"), 1, false));
    REQUIRE(s.size() == 1);
    const HistoryEntry e = s.entries()[0];
    // 20261111 ZJH 主路字段 = 第一路（列表与 NG 墙照旧用它）
    REQUIRE_FALSE(e.imgPreview.isNull());
    CHECK(e.imgPreview.size() == QSize(64, 48));
    CHECK(qGray(e.imgPreview.pixel(0, 0)) == 64);
    // 20261111 ZJH 各路：三条，路名、图幅、灰度各不相同
    REQUIRE(e.vecRoutes.size() == 3);
    CHECK(e.vecRoutes[0].strLabel == QStringLiteral("甲"));
    CHECK(e.vecRoutes[1].strLabel == QStringLiteral("乙"));
    CHECK(e.vecRoutes[2].strLabel == QStringLiteral("丙"));
    CHECK(e.vecRoutes[0].imgPreview.size() == QSize(64, 48));
    CHECK(e.vecRoutes[1].imgPreview.size() == QSize(80, 60));
    CHECK(e.vecRoutes[2].imgPreview.size() == QSize(96, 72));
    CHECK(qGray(e.vecRoutes[0].imgPreview.pixel(0, 0)) == 64);
    CHECK(qGray(e.vecRoutes[1].imgPreview.pixel(0, 0)) == 80);
    CHECK(qGray(e.vecRoutes[2].imgPreview.pixel(0, 0)) == 96);
    for (const HistoryRouteImage& ri : e.vecRoutes) {   // 20261111 ZJH 每一路都有缩略图（长边 ≤ 160）
        REQUIRE_FALSE(ri.imgThumb.isNull());
        CHECK(ri.imgThumb.width() <= 160);
    }
    // 20261111 ZJH 第一路沿用主路那张（隐式共享），不重复缩：NG 件三路各缩一次（主路缩的算第一路）= 3 次
    CHECK(nCalls == 3);
    // 20261111 ZJH OK 件：缩略图（节流规则同主路，第一张必做），各路都有、没有回看大图
    s.onRecord(multiRec(QStringLiteral("多路"), 2, true));
    const HistoryEntry eOk = s.entries()[0];
    REQUIRE(eOk.vecRoutes.size() == 3);
    for (int i = 0; i < 3; ++i) {
        INFO("route " << i);
        CHECK_FALSE(eOk.vecRoutes[static_cast<qsizetype>(i)].imgThumb.isNull());
        CHECK(eOk.vecRoutes[static_cast<qsizetype>(i)].imgPreview.isNull());
    }
    CHECK(qGray(eOk.vecRoutes[2].imgThumb.pixel(0, 0)) == 96);
}

TEST_CASE("HistoryStore multi-route: a single-route record (splitter says one route or does not apply) is exactly as before - no per-route images") {
    HistoryStore s(200, 50);
    s.setRouteSplitter(threeRouteSplitter());
    s.setThumbnailFn([](const HalconCpp::HImage& ho, int nSide) { return sizeTaggedThumb(ho, nSide); });
    s.onRecord(rec(QStringLiteral("单路"), 1, false, makeSizedFrame(QStringLiteral("Cam1"), 64, 48)));   // 20261111 ZJH 拆分函数对它交空
    REQUIRE(s.size() == 1);
    CHECK(s.entries()[0].vecRoutes.isEmpty());
    CHECK_FALSE(s.entries()[0].imgPreview.isNull());   // 20261111 ZJH 主路字段照旧
    // 20261111 ZJH 拆分函数只交回一路：同样不留各路
    s.setRouteSplitter([](const RecordView& v) {
        QVector<HistoryRouteSource> out;
        out.push_back(HistoryRouteSource{QStringLiteral("唯一"), v});
        return out;
    });
    s.onRecord(rec(QStringLiteral("单路"), 2, false, makeSizedFrame(QStringLiteral("Cam1"), 64, 48)));
    CHECK(s.entries()[0].vecRoutes.isEmpty());
    // 20261111 ZJH 没装拆分函数（缺省）：全部单路
    HistoryStore s2(200, 50);
    s2.setThumbnailFn([](const HalconCpp::HImage& ho, int nSide) { return sizeTaggedThumb(ho, nSide); });
    s2.onRecord(multiRec(QStringLiteral("多路"), 1, false));
    CHECK(s2.entries()[0].vecRoutes.isEmpty());
}

TEST_CASE("HistoryStore multi-route: the capacity limit still holds, and the preview-count limit (counted in images, one per route) releases the older parts' per-route previews while keeping their thumbnails") {
    HistoryStore s(3, 1);   // 20261111 ZJH 只留 3 件、只留 1 张回看大图
    s.setRouteSplitter(threeRouteSplitter());
    s.setThumbnailFn([](const HalconCpp::HImage& ho, int nSide) { return sizeTaggedThumb(ho, nSide); });
    for (quint64 nSeq = 1; nSeq <= 5; ++nSeq) s.onRecord(multiRec(QStringLiteral("多路"), nSeq, false));   // 20261111 ZJH 五件 NG
    CHECK(s.size() == 3);   // 20261111 ZJH 容量上限仍生效：序号 1、2 被挤出
    CHECK(s.find(QStringLiteral("多路"), 2) == nullptr);
    REQUIRE(s.find(QStringLiteral("多路"), 3));
    REQUIRE(s.find(QStringLiteral("多路"), 5));
    // 20261111 ZJH 评审轻微 2：预算按张数计（多路件每路一张）。只留 1 张：最新一件只留第一路的大图（主路大图 = 第一路），其余路放掉、缩略图留着
    {
        const HistoryEntry* pNewest = s.find(QStringLiteral("多路"), 5);
        REQUIRE(pNewest);
        REQUIRE(pNewest->vecRoutes.size() == 3);
        CHECK_FALSE(pNewest->imgPreview.isNull());
        CHECK_FALSE(pNewest->vecRoutes[0].imgPreview.isNull());
        CHECK(pNewest->vecRoutes[1].imgPreview.isNull());
        CHECK(pNewest->vecRoutes[2].imgPreview.isNull());
        for (const HistoryRouteImage& ri : pNewest->vecRoutes) CHECK_FALSE(ri.imgThumb.isNull());
    }
    for (quint64 nSeq : {quint64(3), quint64(4)}) {
        const HistoryEntry* pe = s.find(QStringLiteral("多路"), nSeq);
        REQUIRE(pe);
        REQUIRE(pe->vecRoutes.size() == 3);
        CHECK(pe->imgPreview.isNull());
        for (const HistoryRouteImage& ri : pe->vecRoutes) {
            CHECK(ri.imgPreview.isNull());
            CHECK_FALSE(ri.imgThumb.isNull());
        }
    }
}

// 20261111 ZJH 评审轻微 2：回看大图按「张数」计预算，N 路件占 N 张——4 路件、nNgPreviews = 2 时，全台账留着的大图总张数不超过 2，且先保最新的
TEST_CASE("HistoryStore multi-route: the preview budget counts images, so four-route parts never keep more than nNgPreviews previews in total, newest first") {
    HistoryStore s(20, 2);   // 20261111 ZJH 只留 2 张回看大图
    s.setRouteSplitter([](const RecordView& v) {   // 20261111 ZJH 四路拆分：主帧 + 三个同组帧
        QVector<HistoryRouteSource> out;
        if (v.strStation != QStringLiteral("四路") || !v.pFrame) return out;
        const QStringList lstLabels = {QStringLiteral("甲"), QStringLiteral("乙"), QStringLiteral("丙"), QStringLiteral("丁")};
        for (int i = 0; i < 4; ++i) {
            RecordView rv = v;
            rv.pFrame = i == 0 ? v.pFrame : v.pFrame->vecPeers[static_cast<size_t>(i) - 1];
            out.push_back(HistoryRouteSource{lstLabels.at(i), rv});
        }
        return out;
    });
    s.setThumbnailFn([](const HalconCpp::HImage& ho, int nSide) { return sizeTaggedThumb(ho, nSide); });
    const auto fnFour = [](quint64 nSeq) {   // 20261111 ZJH 一件四路 NG
        auto pMain = makeSizedFrame(QStringLiteral("@route/甲"), 64, 48);
        pMain->vecPeers.push_back(makeSizedFrame(QStringLiteral("@route/乙"), 80, 60));
        pMain->vecPeers.push_back(makeSizedFrame(QStringLiteral("@route/丙"), 96, 72));
        pMain->vecPeers.push_back(makeSizedFrame(QStringLiteral("@route/丁"), 112, 84));
        return rec(QStringLiteral("四路"), nSeq, false, pMain);
    };
    s.onRecord(fnFour(1));
    s.onRecord(fnFour(2));
    int nTotal = 0;   // 20261111 ZJH 全台账各路大图总张数
    for (const HistoryEntry& e : s.entries()) for (const HistoryRouteImage& ri : e.vecRoutes) if (!ri.imgPreview.isNull()) ++nTotal;
    CHECK(nTotal == 2);   // 20261111 ZJH 预算 2 张：不是 8 张
    const HistoryEntry* pNew = s.find(QStringLiteral("四路"), 2);
    const HistoryEntry* pOld = s.find(QStringLiteral("四路"), 1);
    REQUIRE(pNew);
    REQUIRE(pOld);
    CHECK_FALSE(pNew->vecRoutes[0].imgPreview.isNull());   // 20261111 ZJH 最新件先保：第一、二路
    CHECK_FALSE(pNew->vecRoutes[1].imgPreview.isNull());
    CHECK(pNew->vecRoutes[2].imgPreview.isNull());
    CHECK(pOld->vecRoutes[0].imgPreview.isNull());          // 20261111 ZJH 旧件一张大图都不留，缩略图留着
    CHECK_FALSE(pOld->vecRoutes[0].imgThumb.isNull());
}
