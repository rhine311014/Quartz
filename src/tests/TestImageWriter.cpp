// 20260913 ZJH HC3-T2：异步存图。四组判据各照住一个设计选择——
//   ① **写盘不在提交线程上**，且提交方拿得到「这张没保住」的回报；
//   ② **持住源帧直到写完**——这与显示出口正好相反（那边产出小图后立刻放掉帧）：
//      写盘发生在另一条线程、另一个时刻，池块不能在这期间被回收；
//   ③ 配额滚动删除**按时间从旧到新删**，且留 10% 余量（否则每写一张都触发一次全目录扫描）；
//      20260927 ZJH ① P0：配额移交清盘线程 DiskJanitor（按日期目录粒度），这一组判据随之迁到 TestDiskJanitor；
//   ④ 坏路径 / 不支持的格式要**计数可见**且不影响后续。
//   ⑤ 20260927 ZJH ① P0：四种格式都落在**实际的**扩展名上（tiff → .tif、jpeg → .jpg），不留双扩展名；
//   ⑥ JPEG 质量真的生效（'jpeg 90' 语法）；
//   ⑦ 写完回报带实际路径与字节数；在途令牌在写完 / 写失败 / 被拒三条路上都被放掉；
//   ⑧ 停机排空超时放弃的也回报「没写成」（评审：否则库里的图状态永远停在「已交写」）；
//   ⑨ 在途额度等帧放掉之后才还（ImageWriteJob 成员析构顺序：图 → 池 → 额度）；
//   基准（缺省跳过）：20 MP 各格式写盘耗时与文件大小，`--no-skip -tc="*bench20mp*"` 手跑。
#include "ImageWriter.h"
#include <doctest/doctest.h>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>        // 20260927 ZJH ① P0：基准用例删临时文件
#include <QFileInfo>
#include <QHash>        // 20260929 ZJH 16 位图用例收写完回报
#include <QMutex>       // 20260927 ZJH ① P0：用例⑤收集写完回报
#include <QTemporaryDir>
#include <QThread>
#include <QVector>
#include <algorithm>   // 20260927 ZJH ① P0：基准用例排序取中位数
#include <atomic>      // 20260927 ZJH ① P0：在途令牌计数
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

namespace {
// 20260927 ZJH ① P0：令牌——析构时把计数减一。用它照住「在途额度在每条路上都还回去了」
std::shared_ptr<void> makeToken(const std::shared_ptr<std::atomic<int>>& pCount) {
    ++*pCount;
    return std::shared_ptr<void>(nullptr, [pCount](void*) { --*pCount; });
}
}

TEST_CASE("存图 ⑤: 四种格式都落在实际的扩展名上，不留双扩展名") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    ImageWriter::Config cfg;
    cfg.nCapacity = 32;
    ImageWriter writer(cfg);
    REQUIRE(writer.start());

    // 20260927 ZJH （格式，调用方给的路径，应落盘的路径）。HC3 原实现 tiff / jpeg 必失败：
    // 它检查的是 base.tiff / base.jpeg，HALCON 实际写的是 .tif / .jpg
    struct Case { QString strFmt; QString strIn; QString strOut; };
    const QString d = tmp.path();
    const QVector<Case> vecCases = {
        {QStringLiteral("bmp"),  d + QStringLiteral("/a"),       d + QStringLiteral("/a.bmp")},
        {QStringLiteral("png"),  d + QStringLiteral("/b"),       d + QStringLiteral("/b.png")},
        {QStringLiteral("tiff"), d + QStringLiteral("/c"),       d + QStringLiteral("/c.tif")},
        {QStringLiteral("jpeg"), d + QStringLiteral("/e"),       d + QStringLiteral("/e.jpg")},
        {QStringLiteral("tiff"), d + QStringLiteral("/f.tiff"),  d + QStringLiteral("/f.tiff")},   // 认可的长扩展名原样用
        {QStringLiteral("jpeg"), d + QStringLiteral("/g.jpeg"),  d + QStringLiteral("/g.jpeg")},
        {QStringLiteral("tif"),  d + QStringLiteral("/h.tif"),   d + QStringLiteral("/h.tif")},
        {QStringLiteral("tiff lzw"), d + QStringLiteral("/j"),   d + QStringLiteral("/j.tif")},       // 无损压缩 TIFF
        {QStringLiteral("bmp"),  d + QStringLiteral("/i.png"),   d + QStringLiteral("/i.png.bmp")},   // 扩展名与格式不符：补上，不让 bmp 顶着 .png 的名字
        {QStringLiteral("png"),  d + QStringLiteral("/sub/k/l"), d + QStringLiteral("/sub/k/l.png")},  // 多层目录一次建出（按日期分目录要靠它）
    };
    QMutex m;
    QStringList lstReported;
    QVector<qint64> vecBytes;
    for (const Case& c : vecCases) {
        ImageWriteJob job;
        job.hoImage = makeImage(160, 120);
        job.strPath = c.strIn;
        job.strFormat = c.strFmt;
        job.fnDone = [&m, &lstReported, &vecBytes](bool bOk, const QString& strFinal, qint64 nBytes, const QString&) {
            QMutexLocker l(&m);
            if (bOk) { lstReported << strFinal; vecBytes << nBytes; }
        };
        REQUIRE(writer.submit(job));
    }
    writer.stop();

    const ImageWriter::Stats st = writer.stats();
    INFO("written=" << st.nWritten << " failed=" << st.nFailed);
    CHECK(st.nFailed == 0);
    CHECK(st.nWritten == static_cast<quint64>(vecCases.size()));
    for (const Case& c : vecCases) {
        INFO(c.strFmt.toStdString() << " " << c.strOut.toStdString());
        CHECK(QFileInfo::exists(c.strOut));
        CHECK(lstReported.contains(c.strOut));   // 回报的就是实际落盘路径
        // 20260927 ZJH 不管 HALCON 自己补不补扩展名，盘上都不许留一个双扩展名的文件
        const QString strExt = QFileInfo(c.strOut).suffix();
        CHECK_FALSE(QFileInfo::exists(c.strOut + QStringLiteral(".") + strExt));
    }
    REQUIRE(vecBytes.size() == vecCases.size());
    for (qint64 n : vecBytes) CHECK(n > 0);
}

TEST_CASE("存图 ⑥: JPEG 质量真的生效（HALCON 写法 'jpeg 90'）") {
    QString strFmt, strExt;
    REQUIRE(ImageWriter::formatSpec(QStringLiteral("jpeg"), 90, &strFmt, &strExt));
    CHECK(strFmt == QStringLiteral("jpeg 90"));
    CHECK(strExt == QStringLiteral("jpg"));
    REQUIRE(ImageWriter::formatSpec(QStringLiteral("JPG"), 0, &strFmt, &strExt));
    CHECK(strFmt == QStringLiteral("jpeg"));    // 0 = HALCON 缺省
    REQUIRE(ImageWriter::formatSpec(QStringLiteral("jpeg"), 101, &strFmt, &strExt));
    CHECK(strFmt == QStringLiteral("jpeg"));    // 越界当没给
    REQUIRE(ImageWriter::formatSpec(QStringLiteral("tiff"), 90, &strFmt, &strExt));
    CHECK(strFmt == QStringLiteral("tiff"));    // 质量只对 jpeg 有效
    CHECK(strExt == QStringLiteral("tif"));
    REQUIRE(ImageWriter::formatSpec(QStringLiteral(" TIFF LZW "), 0, &strFmt, &strExt));
    CHECK(strFmt == QStringLiteral("tiff lzw"));   // 无损压缩 TIFF，落盘仍是 .tif
    CHECK(strExt == QStringLiteral("tif"));
    CHECK_FALSE(ImageWriter::formatSpec(QStringLiteral("xyz"), 0, &strFmt, &strExt));

    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    ImageWriter writer(ImageWriter::Config{});
    REQUIRE(writer.start());
    const HImage hoImg = makeImage(640, 480);   // 白噪声：质量对大小的影响最明显
    for (int nQ : {20, 95}) {
        ImageWriteJob job;
        job.hoImage = hoImg;
        job.strPath = tmp.path() + QStringLiteral("/q%1").arg(nQ);
        job.strFormat = QStringLiteral("jpeg");
        job.nJpegQuality = nQ;
        REQUIRE(writer.submit(job));
    }
    writer.stop();
    const qint64 n20 = QFileInfo(tmp.path() + QStringLiteral("/q20.jpg")).size();
    const qint64 n95 = QFileInfo(tmp.path() + QStringLiteral("/q95.jpg")).size();
    INFO("q20=" << n20 << " q95=" << n95);
    REQUIRE(n20 > 0);
    CHECK(n95 > n20 * 2);   // 质量 95 的文件明显更大——质量参数真的传进去了
}

TEST_CASE("存图 ⑦: 写完回报带路径与字节数；在途令牌在三条路上都被放掉") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    auto pCount = std::make_shared<std::atomic<int>>(0);

    ImageWriter::Config cfg;
    cfg.nCapacity = 1;
    ImageWriter writer(cfg);
    REQUIRE(writer.start());

    std::atomic<int> nDoneOk{0}, nDoneFail{0};
    std::atomic<qint64> nLastBytes{0};
    const auto fnDone = [&](bool bOk, const QString&, qint64 nBytes, const QString&) {
        if (bOk) { ++nDoneOk; nLastBytes = nBytes; } else { ++nDoneFail; }
    };
    // 20260927 ZJH ① 写成功：回报 ok + 字节数；写完后令牌放掉
    {
        ImageWriteJob job;
        job.hoImage = makeImage(256, 256);
        job.strPath = tmp.path() + QStringLiteral("/ok.png");
        job.fnDone = fnDone;
        job.pToken = makeToken(pCount);
        REQUIRE(writer.submit(std::move(job)));
    }
    REQUIRE(waitUntil([&] { return nDoneOk.load() == 1; }, 10000));
    CHECK(nLastBytes.load() == QFileInfo(tmp.path() + QStringLiteral("/ok.png")).size());
    CHECK(waitUntil([&] { return pCount->load() == 0; }, 2000));

    // 20260927 ZJH ② 写失败（不支持的格式）：回报 fail；令牌同样放掉
    {
        ImageWriteJob job;
        job.hoImage = makeImage(32, 32);
        job.strPath = tmp.path() + QStringLiteral("/bad");
        job.strFormat = QStringLiteral("xyz");
        job.fnDone = fnDone;
        job.pToken = makeToken(pCount);
        REQUIRE(writer.submit(std::move(job)));
    }
    REQUIRE(waitUntil([&] { return nDoneFail.load() == 1; }, 10000));
    CHECK(waitUntil([&] { return pCount->load() == 0; }, 2000));

    // 20260927 ZJH ③ 被拒（停机之后不再收）：submit 返回 false，令牌随被丢弃的 job 放掉，回报不调（没写过）
    writer.stop();
    {
        ImageWriteJob job;
        job.hoImage = makeImage(32, 32);
        job.strPath = tmp.path() + QStringLiteral("/late.png");
        job.fnDone = fnDone;
        job.pToken = makeToken(pCount);
        CHECK_FALSE(writer.submit(std::move(job)));
    }
    CHECK(pCount->load() == 0);
    CHECK(nDoneOk.load() == 1);
    CHECK(nDoneFail.load() == 1);
}

TEST_CASE("存图 ⑧: 停机排空超时放弃的也回报「没写成」，令牌全部放掉") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    auto pCount = std::make_shared<std::atomic<int>>(0);
    ImageWriter::Config cfg;
    cfg.nCapacity = 64;
    cfg.nDrainMs = 1;   // 20260927 ZJH 排空只给 1 ms：写完第一张就超时，剩下的全部放弃
    ImageWriter writer(cfg);
    REQUIRE(writer.start());
    std::atomic<int> nOk{0}, nFail{0};
    for (int i = 0; i < 20; ++i) {
        ImageWriteJob job;
        job.hoImage = makeImage(1024, 768);
        job.strPath = tmp.path() + QStringLiteral("/d_%1.png").arg(i);
        job.fnDone = [&nOk, &nFail](bool bOk, const QString&, qint64, const QString&) { if (bOk) ++nOk; else ++nFail; };
        job.pToken = makeToken(pCount);
        REQUIRE(writer.submit(std::move(job)));
    }
    writer.stop();
    const ImageWriter::Stats st = writer.stats();
    INFO("written=" << st.nWritten << " abandoned=" << st.nAbandoned << " failed=" << st.nFailed);
    CHECK(st.nAbandoned > 0);
    CHECK(nOk.load() == static_cast<int>(st.nWritten));
    CHECK(nFail.load() == static_cast<int>(st.nAbandoned + st.nFailed));   // 放弃的也回报了
    CHECK(pCount->load() == 0);                                             // 在途额度一张不漏地还回去
}

TEST_CASE("存图 ⑨: 在途额度等帧放掉之后才还（成员析构顺序）") {
    // 20260927 ZJH 评审（线程线）：ImageWriteJob 的 pToken 若比 pKeepAlive 先析构，额度先还、池块后还——
    // 工位能在旧块还没归还时再塞一张进来，同一台相机实际扣住 K+1 块，帧账里的「在途 K」就不是实数。
    // 在令牌的删除器里看帧的保活标记：那一刻帧必须已经放掉（引用计数回到基线）
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    auto pMarker = std::make_shared<int>(9);
    const long nBase = pMarker.use_count();
    std::atomic<long> nSeenAtRelease{-1};
    ImageWriter writer(ImageWriter::Config{});
    REQUIRE(writer.start());
    {
        const FramePtr pFrame = makeFrame(320, 240, pMarker);
        ImageWriteJob job;
        job.hoImage = pFrame->hoImage;
        job.pKeepAlive = pFrame;
        job.strPath = tmp.path() + QStringLiteral("/order.png");
        std::weak_ptr<int> wpMarker = pMarker;
        job.pToken = std::shared_ptr<void>(nullptr, [wpMarker, &nSeenAtRelease](void*) {
            const std::shared_ptr<int> p = wpMarker.lock();
            nSeenAtRelease = p ? p.use_count() - 1 : 0;   // 减掉 lock() 自己这一份
        });
        REQUIRE(writer.submit(std::move(job)));
    }
    writer.stop();
    CHECK(QFileInfo::exists(tmp.path() + QStringLiteral("/order.png")));
    CHECK(nSeenAtRelease.load() == nBase);   // 还额度时帧已放掉
}

// 20260927 ZJH ① P0：20 MP 写盘基准。缺省跳过（慢、且结果依机器而定）；手跑：
//   quartz_tests.exe -sf="*TestImageWriter*" -tc="*bench20mp*" --no-skip
// 环境变量 QUARTZ_BENCH_IMAGE 指一张真图（缺省用 5472×3648 的合成纹理图），QUARTZ_BENCH_DIR 指输出目录（缺省临时目录——
// 注意临时目录一般在 C 盘，与数据盘可能不是同一块）。每种格式写 5 次，报中位数 / 最大耗时与文件大小
// 20260929 ZJH 16 位图（先红后绿）：bmp / jpeg 只收 8 位（HALCON write_image 文档），原来照写照失败——例图 16 位时 NG 图写 BMP 全失败。
// 用户 09-28 裁定改存 PNG（保留 16 位）：实际路径换成 .png、回报的就是它、读回来仍是 16 位；png / tiff 原样；8 位图不受影响；
// 其余装不下的组合（real 存 bmp）当场说清要改 tiff，不给 HALCON 那句看不懂的原话
TEST_CASE("存图 ⑩: 16 位图存 bmp / jpeg 改存 png（保留 16 位）；png / tiff 原样；real 存 bmp 说清改 tiff") {
    HImage img16;
    img16.GenImageConst("uint2", 64, 48);
    img16 = img16.ScaleImage(1.0, 1000.0);   // 灰度 1000：超过 8 位才看得出保没保住
    HImage imgReal;
    imgReal.GenImageConst("real", 64, 48);
    // 纯函数：先定能存的格式（落盘出口要先拿它算路径——库里记的路径与盘上的文件必须同一个扩展名）
    CHECK(ImageWriter::storableFormat(QStringLiteral("bmp"), img16) == QStringLiteral("png"));
    CHECK(ImageWriter::storableFormat(QStringLiteral("jpeg"), img16) == QStringLiteral("png"));
    CHECK(ImageWriter::storableFormat(QStringLiteral("JPG"), img16) == QStringLiteral("png"));
    CHECK(ImageWriter::storableFormat(QStringLiteral("png"), img16) == QStringLiteral("png"));
    CHECK(ImageWriter::storableFormat(QStringLiteral("tiff lzw"), img16) == QStringLiteral("tiff lzw"));
    CHECK(ImageWriter::storableFormat(QStringLiteral("bmp"), makeImage(64, 48)) == QStringLiteral("bmp"));   // 8 位不动
    CHECK(ImageWriter::storableFormat(QStringLiteral("bmp"), imgReal) == QStringLiteral("bmp"));   // 别的类型不替它换：写盘时说清
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    ImageWriter::Config cfg;
    cfg.nCapacity = 16;
    ImageWriter writer(cfg);
    REQUIRE(writer.start());
    const QString d = tmp.path();
    struct Case { QString strFmt; QString strIn; HImage img; bool bOk; QString strOut; };
    const QVector<Case> vecCases = {
        {QStringLiteral("bmp"),  d + QStringLiteral("/a"),     img16,   true,  d + QStringLiteral("/a.png")},
        {QStringLiteral("jpeg"), d + QStringLiteral("/b.jpg"), img16,   true,  d + QStringLiteral("/b.png")},   // 带着原格式扩展名：换掉，不叠
        {QStringLiteral("png"),  d + QStringLiteral("/c"),     img16,   true,  d + QStringLiteral("/c.png")},
        {QStringLiteral("tiff"), d + QStringLiteral("/e"),     img16,   true,  d + QStringLiteral("/e.tif")},
        {QStringLiteral("bmp"),  d + QStringLiteral("/f"),     imgReal, false, QString()},
    };
    QMutex m;
    QHash<QString, QString> mapDone;   // 输入路径 → "ok:<实际路径>" / "err:<原因>"
    for (const Case& c : vecCases) {
        ImageWriteJob job;
        job.hoImage = c.img;
        job.strPath = c.strIn;
        job.strFormat = c.strFmt;
        const QString strIn = c.strIn;
        job.fnDone = [&m, &mapDone, strIn](bool bOk, const QString& strFinal, qint64, const QString& strErr) {
            QMutexLocker l(&m);
            mapDone.insert(strIn, bOk ? QStringLiteral("ok:") + strFinal : QStringLiteral("err:") + strErr);
        };
        REQUIRE(writer.submit(job));
    }
    writer.stop();
    for (const Case& c : vecCases) {
        INFO(c.strFmt.toStdString() << " " << c.strIn.toStdString() << " -> " << mapDone.value(c.strIn).toStdString());
        if (c.bOk) {
            CHECK(mapDone.value(c.strIn) == QStringLiteral("ok:") + c.strOut);
            REQUIRE(QFileInfo::exists(c.strOut));
            HImage back;
            back.ReadImage(c.strOut.toStdString().c_str());
            CHECK(QString::fromUtf8(back.GetImageType()[0].S().Text()) == QStringLiteral("uint2"));   // 16 位保住了
            CHECK(back.GetGrayval(10, 10).I() == 1000);
        } else {
            CHECK(mapDone.value(c.strIn).startsWith(QStringLiteral("err:")));
            CHECK(mapDone.value(c.strIn).contains(QStringLiteral("tiff")));   // 说清改用什么
        }
    }
    CHECK_FALSE(QFileInfo::exists(d + QStringLiteral("/a.bmp")));
    CHECK_FALSE(QFileInfo::exists(d + QStringLiteral("/b.jpg")));
}

TEST_CASE("存图基准 bench20mp：各格式写盘耗时" * doctest::skip()) {
    HImage hoImg;
    const QByteArray baImg = qgetenv("QUARTZ_BENCH_IMAGE");
    if (!baImg.isEmpty()) {
        hoImg.ReadImage(HTuple(baImg.constData()));
    } else {
        HImage hoBase;
        hoBase.GenImageConst("byte", 5472, 3648);
        hoImg = hoBase.AddNoiseWhite(25).MeanImage(5, 5);   // 平滑过的噪声：比白噪声更像真图的可压缩性
    }
    Hlong nW = 0, nH = 0;
    hoImg.GetImageSize(&nW, &nH);
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QByteArray baDir = qgetenv("QUARTZ_BENCH_DIR");
    const QString strDir = baDir.isEmpty() ? tmp.path() : QString::fromLocal8Bit(baDir);
    REQUIRE(QDir().mkpath(strDir));
    MESSAGE("image " << nW << "x" << nH << " dir " << strDir.toStdString());
    const QStringList lstFmt = {QStringLiteral("bmp"), QStringLiteral("png"), QStringLiteral("png fastest"), QStringLiteral("png 1"),
                                QStringLiteral("jpeg 90"), QStringLiteral("jpeg 75"), QStringLiteral("tiff"), QStringLiteral("tiff lzw")};
    for (const QString& strFmt : lstFmt) {
        const QString strExt = strFmt.startsWith(QStringLiteral("png")) ? QStringLiteral("png")
                             : strFmt.startsWith(QStringLiteral("jpeg")) ? QStringLiteral("jpg")
                             : strFmt.startsWith(QStringLiteral("tiff")) ? QStringLiteral("tif") : QStringLiteral("bmp");
        QVector<qint64> vecMs;
        qint64 nBytes = 0;
        for (int i = 0; i < 5; ++i) {
            const QString strPath = strDir + QStringLiteral("/bench_%1_%2.%3").arg(QString(strFmt).replace(QLatin1Char(' '), QLatin1Char('_'))).arg(i).arg(strExt);
            QElapsedTimer t;
            t.start();
            hoImg.WriteImage(HTuple(strFmt.toUtf8().constData()), HTuple(0), HTuple(strPath.toUtf8().constData()));
            vecMs << t.elapsed();
            nBytes = QFileInfo(strPath).size();
            QFile::remove(strPath);
        }
        std::sort(vecMs.begin(), vecMs.end());
        MESSAGE(strFmt.toStdString() << ": p50 " << vecMs[2] << " ms, max " << vecMs[4] << " ms, " << (nBytes / 1024) << " KiB");
    }
}
