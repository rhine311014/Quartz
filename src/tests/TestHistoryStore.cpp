// 20260915 ZJH M3-T4：历史台账——环形上限、最新在前、NG 过滤（被停止的不算 NG）、按工位+序号找回、
// 缩略图策略（NG 一定做且留大图；OK 按工位节流；回看大图只留最近 N 张）、绝不持帧（入账后帧的引用计数不变）
#include <doctest/doctest.h>
#include "HistoryStore.h"
#include <HalconCpp.h>
#include <QSignalSpy>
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
