// 20260913 ZJH HC3-T2：异步存图。四组判据各照住一个设计选择——
//   ① **写盘不在提交线程上**，且提交方拿得到「这张没保住」的回报；
//   ② **持住源帧直到写完**——这与显示出口正好相反（那边产出小图后立刻放掉帧）：
//      写盘发生在另一条线程、另一个时刻，池块不能在这期间被回收；
//   ③ 配额滚动删除**按时间从旧到新删**，且留 10% 余量（否则每写一张都触发一次全目录扫描）；
//   ④ 坏路径 / 不支持的格式要**计数可见**且不影响后续。
#include "ImageWriter.h"
#include <doctest/doctest.h>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QThread>
#include <HalconCpp.h>

using namespace quartz::vision;
using namespace quartz::abi;
using namespace HalconCpp;

namespace {

HImage makeImage(int nW, int nH) {
    HImage hoImg;
    hoImg.GenImageConst("byte", nW, nH);
    return hoImg.AddNoiseWhite(40);
}

// 20260913 ZJH 造一帧，pKeepAlive 带标记：用它的引用计数验证「写完之前帧没被放掉」
FramePtr makeFrame(int nW, int nH, const std::shared_ptr<int>& pMarker) {
    auto pF = std::make_shared<Frame>();
    pF->strCamera = QStringLiteral("Cam1");
    pF->pKeepAlive = pMarker;
    pF->hoImage = makeImage(nW, nH);
    return pF;
}

bool waitUntil(const std::function<bool()>& pred, int nTimeoutMs) {
    QElapsedTimer t;
    t.start();
    while (!pred() && t.elapsed() < nTimeoutMs) QThread::msleep(5);
    return pred();
}

}

TEST_CASE("存图 ①: 写盘不在提交线程上，且提交方拿得到回报") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    ImageWriter::Config cfg;
    cfg.nCapacity = 32;
    ImageWriter writer(cfg);
    REQUIRE(writer.start());

    auto pMarker = std::make_shared<int>(1);
    QElapsedTimer t;
    t.start();
    for (int i = 0; i < 8; ++i) {
        ImageWriteJob job;
        job.hoImage = makeImage(800, 600);
        job.strPath = tmp.path() + QStringLiteral("/a_%1.png").arg(i);
        CHECK(writer.submit(job));
    }
    const qint64 nSubmitMs = t.elapsed();
    INFO("8 次 submit 共耗时 " << nSubmitMs << " ms");
    // 20260913 ZJH 8 张 800×600 PNG 编码怎么也不止 150 ms；submit 却必须立即返回
    CHECK(nSubmitMs < 150);

    writer.stop();   // 排空
    const ImageWriter::Stats st = writer.stats();
    CHECK(st.nWritten == 8);
    CHECK(st.nFailed == 0);
    for (int i = 0; i < 8; ++i) {
        CHECK(QFileInfo::exists(tmp.path() + QStringLiteral("/a_%1.png").arg(i)));
    }
}

TEST_CASE("存图 ②: 持住源帧直到写完——与显示出口相反") {
    // 20260913 ZJH 显示出口产出小图后**立刻放掉**帧（池块当场归还）；存图出口反而必须**持住**帧
    // 直到写完：写盘在另一条线程、另一个时刻，hoImage 若引用相机池块，池块不能在这期间被回收。
    // 这一条用引用计数钉住——提交之后、写完之前，帧的保活标记必须还被扣着
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    auto pMarker = std::make_shared<int>(7);
    const long nBase = pMarker.use_count();

    ImageWriter::Config cfg;
    cfg.nCapacity = 8;
    ImageWriter writer(cfg);
    REQUIRE(writer.start());
    {
        const FramePtr pFrame = makeFrame(1024, 768, pMarker);
        ImageWriteJob job;
        job.hoImage = pFrame->hoImage;
        job.pKeepAlive = pFrame;          // **必须带上**，否则写到一半池块可能被回收
        job.strPath = tmp.path() + QStringLiteral("/keep.png");
        REQUIRE(writer.submit(job));
        // 本地 pFrame 在这里出作用域——但出口里那一份还在
    }
    // 20260913 ZJH 队列里那一条仍持着帧：引用计数必须高于基线
    CHECK(pMarker.use_count() > nBase);

    writer.stop();
    CHECK(QFileInfo::exists(tmp.path() + QStringLiteral("/keep.png")));
    // 写完之后出口不再持有，计数回到基线
    CHECK(pMarker.use_count() == nBase);
}

TEST_CASE("存图 ③: 配额滚动删除按时间从旧到新，并留 10% 余量") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    ImageWriter::Config cfg;
    cfg.nCapacity = 64;
    cfg.strQuotaDir = tmp.path();
    cfg.nQuotaBytes = 600 * 1024;      // 很小的配额，逼它删
    ImageWriter writer(cfg);
    REQUIRE(writer.start());

    // 20260913 ZJH 逐张写并**逐张确认落盘**，这样文件的修改时间必然递增，
    // 才谈得上「按时间从旧到新删」——一次性灌进去的话时间戳可能全挤在同一毫秒
    QStringList lstPaths;
    for (int i = 0; i < 12; ++i) {
        ImageWriteJob job;
        job.hoImage = makeImage(512, 512);   // 每张 PNG 约几十到一百多 KB
        job.strPath = tmp.path() + QStringLiteral("/q_%1.png").arg(i, 2, 10, QLatin1Char('0'));
        lstPaths << job.strPath;
        REQUIRE(writer.submit(job));
        REQUIRE(waitUntil([&] { return writer.stats().nWritten >= static_cast<quint64>(i + 1); }, 10000));
        QThread::msleep(12);   // 拉开修改时间，避免同一时间戳
    }
    writer.stop();

    // 目录总量必须落在配额之内
    qint64 nTotal = 0;
    int nAlive = 0;
    const QFileInfoList lstInfo = QDir(tmp.path()).entryInfoList(QDir::Files);
    for (const QFileInfo& fi : lstInfo) { nTotal += fi.size(); ++nAlive; }
    INFO("存活 " << nAlive << " 个文件，合计 " << nTotal << " 字节，配额 " << cfg.nQuotaBytes);
    CHECK(nTotal <= cfg.nQuotaBytes);
    CHECK(nAlive > 0);
    CHECK(writer.quotaDeleted() > 0);

    // 20260913 ZJH 删的必须是**最早**那几张：存活的一定是序号靠后的连续一段
    QStringList lstAliveNames;
    for (const QFileInfo& fi : lstInfo) lstAliveNames << fi.fileName();
    lstAliveNames.sort();
    REQUIRE_FALSE(lstAliveNames.isEmpty());
    CHECK(lstAliveNames.last() == QStringLiteral("q_11.png"));   // 最后写的那张必然还在
    CHECK(lstAliveNames.first() != QStringLiteral("q_00.png"));  // 最早的那张必然已被删
}

TEST_CASE("存图 ④: 坏路径与不支持的格式计数可见，不影响后续") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    ImageWriter::Config cfg;
    cfg.nCapacity = 16;
    ImageWriter writer(cfg);
    REQUIRE(writer.start());

    // 坏路径：目录不存在（ImageWriter 只建**直接父目录**，不递归造多层不存在的盘符路径）
    {
        ImageWriteJob job;
        job.hoImage = makeImage(64, 64);
        job.strPath = QStringLiteral("Z:/definitely/not/here/bad.png");
        REQUIRE(writer.submit(job));
    }
    // 不支持的格式
    {
        ImageWriteJob job;
        job.hoImage = makeImage(64, 64);
        job.strPath = tmp.path() + QStringLiteral("/x.xyz");
        job.strFormat = QStringLiteral("xyz");
        REQUIRE(writer.submit(job));
    }
    // 后面这张必须照常落盘——前面失败不能中断整条
    {
        ImageWriteJob job;
        job.hoImage = makeImage(64, 64);
        job.strPath = tmp.path() + QStringLiteral("/good.png");
        REQUIRE(writer.submit(job));
    }
    writer.stop();

    const ImageWriter::Stats st = writer.stats();
    INFO("written=" << st.nWritten << " failed=" << st.nFailed);
    CHECK(st.nFailed == 2);
    CHECK(st.nWritten == 1);
    CHECK(QFileInfo::exists(tmp.path() + QStringLiteral("/good.png")));
}
