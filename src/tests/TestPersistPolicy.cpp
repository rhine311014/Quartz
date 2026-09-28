// 20260927 ZJH ① 结果落库与按条件存图：出口的纯函数。判据——
//   ① 五种模式逐条断言存不存；超时（无帧）一律不存；中止算 NG；
//      20260927 ZJH 评审 v2（R2）：订正——中止**不存图**（只写库），也不推抽样计数；
//   ② 抽样取第 1、N+1…件（开机第一件必存），NG 全存时 NG 不占抽样名额；
//   ③ 工位名做目录名：Windows 非法字符、尾部点与空格、保留设备名都处理；工位名里的「%1」不会被当成占位符；
//   ④ 路径形如 images/<日期>/<工位>/<OK|NG>/<HHmmss>_<zzz>_P<件号>_S<序号>.<扩展名>，日期与时刻是本地墙钟；
//   ⑤ 清盘只认自己写的文件名与真实的日期目录名。
#include "PersistPolicy.h"
#include <doctest/doctest.h>
#include <QDateTime>

using namespace quartz::vision;

namespace {
ImagePolicy policyOf(ImageSaveMode mode) {
    ImagePolicy p;
    p.mode = mode;
    return p;
}
}

TEST_CASE("落盘策略 ①: 五种模式存不存、超时不存、格式按判定分开") {
    quint64 nCounter = 0;
    struct Row { ImageSaveMode mode; bool bOk; bool bExpect; };
    const Row rows[] = {
        {ImageSaveMode::Off, true, false},    {ImageSaveMode::Off, false, false},
        {ImageSaveMode::All, true, true},     {ImageSaveMode::All, false, true},
        {ImageSaveMode::NgOnly, true, false}, {ImageSaveMode::NgOnly, false, true},
        {ImageSaveMode::OkOnly, true, true},  {ImageSaveMode::OkOnly, false, false},
    };
    for (const Row& r : rows) {
        INFO(imageSaveModeName(r.mode) << " ok=" << r.bOk);
        CHECK(decideImage(policyOf(r.mode), r.bOk, true, false, &nCounter).bSave == r.bExpect);
        // 20260927 ZJH 没有帧（软触发超时）无论什么模式都不存
        CHECK_FALSE(decideImage(policyOf(r.mode), r.bOk, false, false, &nCounter).bSave);
    }
    ImagePolicy p = policyOf(ImageSaveMode::All);
    p.strFormatNg = QStringLiteral("bmp");
    p.strFormatOk = QStringLiteral("jpeg");
    p.nJpegQuality = 77;
    const ImageDecision dNg = decideImage(p, false, true, false, &nCounter);
    CHECK(dNg.strFormat == QStringLiteral("bmp"));
    const ImageDecision dOk = decideImage(p, true, true, false, &nCounter);
    CHECK(dOk.strFormat == QStringLiteral("jpeg"));
    CHECK(dOk.nJpegQuality == 77);
    CHECK(nCounter == 0);   // 非抽样模式不动计数器
    // 20260927 ZJH 评审 v2（R2）：中止（停线 / 换型打断的一轮）哪种模式都不存图，抽样计数也不动
    ImagePolicy pSample = policyOf(ImageSaveMode::Sample);
    for (ImageSaveMode mode : {ImageSaveMode::All, ImageSaveMode::NgOnly, ImageSaveMode::Sample}) {
        CHECK_FALSE(decideImage(policyOf(mode), false, true, true, &nCounter).bSave);
    }
    CHECK_FALSE(decideImage(pSample, true, true, true, &nCounter).bSave);
    CHECK(nCounter == 0);
}

TEST_CASE("落盘策略 ②: 抽样取第 1、N+1…件；NG 全存时 NG 不占名额") {
    ImagePolicy p = policyOf(ImageSaveMode::Sample);
    p.nSampleEvery = 3;
    p.bSampleKeepNg = true;
    quint64 nCounter = 0;
    // 20260927 ZJH OK OK OK OK NG OK OK OK：OK 按 0、1、2… 编号，存编号 0、3、6 的（第 1、4、8 件）；NG 必存且不推计数器——
    // 所以第 8 件（第 7 个 OK）才轮到，而不是第 7 件
    const bool arrOk[] = {true, true, true, true, false, true, true, true};
    const bool arrExpect[] = {true, false, false, true, true, false, false, true};
    for (int i = 0; i < 8; ++i) {
        INFO("第 " << (i + 1) << " 件");
        CHECK(decideImage(p, arrOk[i], true, false, &nCounter).bSave == arrExpect[i]);
    }
    CHECK(nCounter == 7);   // 7 件 OK 进了抽样
    // 20260927 ZJH 关掉「NG 全存」：NG 与 OK 一起排队抽
    p.bSampleKeepNg = false;
    nCounter = 0;
    CHECK(decideImage(p, false, true, false, &nCounter).bSave);        // 第 1 件（NG）被抽中
    CHECK_FALSE(decideImage(p, false, true, false, &nCounter).bSave);  // 第 2 件 NG 没抽中——这就是关掉的代价
    CHECK_FALSE(decideImage(p, true, true, false, &nCounter).bSave);
    CHECK(decideImage(p, true, true, false, &nCounter).bSave);         // 第 4 件
    // 20260927 ZJH N=1 等于全存；超时不推计数器
    p.nSampleEvery = 1;
    nCounter = 0;
    CHECK(decideImage(p, true, true, false, &nCounter).bSave);
    CHECK(decideImage(p, true, true, false, &nCounter).bSave);
    CHECK_FALSE(decideImage(p, true, false, false, &nCounter).bSave);
    CHECK(nCounter == 2);
}

TEST_CASE("落盘策略 ③: 工位名做目录名") {
    CHECK(stationDirName(QStringLiteral("工位1")) == QStringLiteral("工位1"));
    CHECK(stationDirName(QStringLiteral("A/B\\C:D*E?F\"G<H>I|J")) == QStringLiteral("A_B_C_D_E_F_G_H_I_J"));
    CHECK(stationDirName(QStringLiteral("工位1. ")) == QStringLiteral("工位1"));   // Windows 会吃掉尾部点与空格
    CHECK(stationDirName(QStringLiteral("con")) == QStringLiteral("_con"));
    CHECK(stationDirName(QStringLiteral("COM3.txt")) == QStringLiteral("_COM3.txt"));
    CHECK(stationDirName(QStringLiteral("CONSOLE")) == QStringLiteral("CONSOLE"));   // 只是以 CON 开头不算
    CHECK(stationDirName(QString()) == QStringLiteral("_"));
    CHECK(stationDirName(QStringLiteral("...")) == QStringLiteral("_"));
    CHECK(stationDirName(QStringLiteral("a\tb")) == QStringLiteral("a_b"));
}

TEST_CASE("落盘策略 ④: 路径形状、本地墙钟、工位名里的 %1 不是占位符") {
    const QDateTime dt(QDate(2026, 9, 27), QTime(14, 23, 5, 17));   // 本地时间
    const qint64 nMs = dt.toMSecsSinceEpoch();
    const QString strProd = QString::fromLatin1(kImageTreeProd);
    const QString strReplay = QString::fromLatin1(kImageTreeReplay);
    CHECK(dayString(nMs) == QStringLiteral("2026-09-27"));
    // 20260927 ZJH 评审 v2（R4）：文件名带判定前缀；件号未知（0）省掉 _P 段
    CHECK(imageRelPath(strProd, nMs, QStringLiteral("工位1"), false, 42, 1234, QStringLiteral("bmp"))
          == QStringLiteral("images/2026-09-27/工位1/NG/NG_142305_017_P42_S1234.bmp"));
    CHECK(imageRelPath(strProd, nMs, QStringLiteral("工位1"), true, 0, 1, QStringLiteral("jpg"))
          == QStringLiteral("images/2026-09-27/工位1/OK/OK_142305_017_S1.jpg"));
    // 20260927 ZJH 评审 v2（R1）：回放来源进 images_replay 子树
    CHECK(imageRelPath(strReplay, nMs, QStringLiteral("工位1"), true, 3, 9, QStringLiteral("jpg"))
          == QStringLiteral("images_replay/2026-09-27/工位1/OK/OK_142305_017_P3_S9.jpg"));
    // 20260927 ZJH 链式 .arg() 会把工位名里的 %1 当占位符替换掉；拼接不会
    CHECK(imageRelPath(strProd, nMs, QStringLiteral("站%1%5"), true, 7, 8, QStringLiteral("png"))
          == QStringLiteral("images/2026-09-27/站%1%5/OK/OK_142305_017_P7_S8.png"));
    // 20260927 ZJH 自己生成的名字必须被清盘认得——否则写得出、删不掉，配额永远降不下来
    for (quint64 nPart : {quint64(0), quint64(42)}) {
        for (bool bOk : {true, false}) {
            const QString strName = imageRelPath(strProd, nMs, QStringLiteral("工位1"), bOk, nPart, 1234, QStringLiteral("tif"))
                                        .section(QLatin1Char('/'), -1);
            INFO(strName.toStdString());
            CHECK(isPersistImageName(strName));
        }
    }
}

TEST_CASE("落盘策略 ⑤: 清盘只认自己写的文件名与真实日期目录") {
    CHECK(isPersistImageName(QStringLiteral("NG_142305_017_P42_S1234.bmp")));
    CHECK(isPersistImageName(QStringLiteral("OK_000000_000_S1.JPG")));   // 件号段可省；扩展名不分大小写
    CHECK(isPersistImageName(QStringLiteral("OK_235959_999_P18446744073709551615_S9.tiff")));
    CHECK_FALSE(isPersistImageName(QStringLiteral("142305_017_P42_S1234.bmp")));      // v1 的无前缀名不再认（本出口从没写过）
    CHECK_FALSE(isPersistImageName(QStringLiteral("ng_142305_017_S1.bmp")));          // 前缀只认大写
    CHECK_FALSE(isPersistImageName(QStringLiteral("XX_142305_017_S1.bmp")));
    CHECK_FALSE(isPersistImageName(QStringLiteral("index.json")));
    CHECK_FALSE(isPersistImageName(QStringLiteral("records.sqlite")));
    CHECK_FALSE(isPersistImageName(QStringLiteral("142305_017_P42_S1234.bmp.bak")));
    CHECK_FALSE(isPersistImageName(QStringLiteral("142305_017_P42_S1234.txt")));
    CHECK_FALSE(isPersistImageName(QStringLiteral("我的截图.png")));
    CHECK_FALSE(isPersistImageName(QStringLiteral("142305_017_P42.bmp")));
    CHECK(isDayDirName(QStringLiteral("2026-09-27")));
    CHECK_FALSE(isDayDirName(QStringLiteral("2026-13-40")));
    CHECK_FALSE(isDayDirName(QStringLiteral("2026-9-27")));
    CHECK_FALSE(isDayDirName(QStringLiteral("logs")));
    CHECK_FALSE(isDayDirName(QStringLiteral("2026-09-27-bak")));
}
