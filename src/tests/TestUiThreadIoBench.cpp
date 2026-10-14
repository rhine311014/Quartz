// ============================================================================
// 20261015 ZJH Q12c-T1 先量（设计 docs/superpowers/specs/2026-10-15-quartz-q12c-ui-thread-io-design.md §1，裁定 Q12c-R1）：
// 界面线程上那几类读写盘各要多久——模板页读写大图（ReadImage / WriteImage png、bmp）、版本核对的 MD5、模板状态轮询读版本清单（N 份 × V 版）、
// 掩模区域文件。跳过型：只在 --no-skip 时跑，结论只在 Release 下作数：
//   build/Release/quartz_tests.exe -tc="Q12c ui thread io bench*" --no-skip
// 环境变量：QZ_BENCH_IMAGE（可选，一张真图的路径：再按它量一遍读写）、QZ_BENCH_REPS（每项重复次数，缺省 5）。控制台表头用英文。
// 数在系统临时目录（本地盘）上量；方案放网络盘时这些读写只会更慢、而且没有上界（SMB 卡住几秒到几十秒），设计 §0 写明为什么照样要挪出界面线程。
// 20261015 ZJH Q12c-T6 加「改后」一段：真方案（一个工位 N 个形状匹配）上量界面线程只剩的拍快照、后台读（不带缓存 = 改前的一次轮询；带缓存且命中 = 改后的常态）。
// ============================================================================
#include "Clock.h"              // 20261015 ZJH foundation::nowUs
#include "HalconEngine.h"       // 20261015 ZJH HALCON 初始化
#include "PluginHost.h"         // 20261015 ZJH Q12c-T6 真插件注册表（规格决定哪些节点要训练）
#include "RecipeDoc.h"          // 20261015 ZJH Q12c-T6 vision::assetPrefixOf
#include "Solution.h"           // 20261015 ZJH Q12c-T6 方案
#include "TemplateStatus.h"     // 20261015 ZJH Q12c-T6 templateStatusSnapshot / templateStatusRead / TemplateManifestCache
#include "TemplateVersions.h"   // 20261015 ZJH 版本清单（TemplateVersionStore / TemplateVersion / fileMd5）
#include "ToolRegistry.h"       // 20261015 ZJH Q12c-T6 注册表
#include <QCoreApplication>     // 20261015 ZJH Q12c-T6 插件目录
#include <QDateTime>            // 20261015 ZJH Q12c-T6 把清单的修改时间拨老（缓存只信老文件）
#include <doctest/doctest.h>
#include <HalconCpp.h>          // 20261015 ZJH 读写图、区域
#include <QDir>                 // 20261015 ZJH 临时目录里的路径
#include <QFile>                // 20261015 ZJH 直接写清单文件
#include <QFileInfo>            // 20261015 ZJH 文件大小
#include <QJsonArray>           // 20261015 ZJH 清单里的版本数组
#include <QJsonDocument>        // 20261015 ZJH 写清单
#include <QJsonObject>          // 20261015 ZJH 清单
#include <QString>              // 20261015 ZJH 路径
#include <QTemporaryDir>        // 20261015 ZJH 临时目录（用完自动删）
#include <QVariantMap>          // 20261015 ZJH 建模键快照
#include <algorithm>            // 20261015 ZJH std::max
#include <cstdio>               // 20261015 ZJH std::printf
#include <functional>           // 20261015 ZJH 计时的活
#include <vector>               // 20261015 ZJH 样本

namespace {
// 20261015 ZJH 把一件活重复 nReps 次，返回均值与最大值（毫秒）
struct IoStat {
    double dMeanMs = 0.0;   // 20261015 ZJH 均值
    double dMaxMs = 0.0;    // 20261015 ZJH 最大（重复次数少，P99 就是最大值，直接报最大）
};
IoStat timeIt(int nReps, const std::function<void()>& fnWork) {
    IoStat s;                 // 20261015 ZJH 结果
    double dSumMs = 0.0;      // 20261015 ZJH 合计
    for (int i = 0; i < nReps; ++i) {   // 20261015 ZJH 逐次计时
        const qint64 nT0 = quartz::foundation::nowUs();   // 20261015 ZJH 开始
        fnWork();                                         // 20261015 ZJH 活
        const double dMs = static_cast<double>(quartz::foundation::nowUs() - nT0) / 1000.0;   // 20261015 ZJH 这一次
        dSumMs += dMs;
        s.dMaxMs = std::max(s.dMaxMs, dMs);
    }
    s.dMeanMs = nReps > 0 ? dSumMs / nReps : 0.0;   // 20261015 ZJH 均值
    return s;                                        // 20261015 ZJH 均值与最大
}

// 20261015 ZJH 合成一张 8 位图：平滑渐变 + ±10 白噪声（PNG 能压一点，比纯噪声像真图；真图另用 QZ_BENCH_IMAGE 量）
HalconCpp::HImage benchImage(int nW, int nH) {
    HalconCpp::HImage hoImg;   // 20261015 ZJH 画布
    hoImg.GenImageSurfaceFirstOrder("byte", 0.02, 0.01, 60.0, nH / 2.0, nW / 2.0, nW, nH);   // 20261015 ZJH 一阶曲面（渐变）
    return hoImg.AddNoiseWhite(10.0);   // 20261015 ZJH 加噪声
}

// 20261015 ZJH 量一张图的读写（png、bmp）与 bmp 文件的 MD5，打一行
void benchImageIo(const QString& strLabel, const HalconCpp::HImage& hoImg, const QString& strDir, int nReps) {
    const QString strPng = QDir(strDir).filePath(QStringLiteral("bench.png"));   // 20261015 ZJH PNG 路径
    const QString strBmp = QDir(strDir).filePath(QStringLiteral("bench.bmp"));   // 20261015 ZJH BMP 路径
    const IoStat sWritePng = timeIt(nReps, [&] { hoImg.WriteImage("png", 0, strPng.toStdString().c_str()); });   // 20261015 ZJH 编 PNG（训练写候选、存进训练文件夹）
    const IoStat sWriteBmp = timeIt(nReps, [&] { hoImg.WriteImage("bmp", 0, strBmp.toStdString().c_str()); });   // 20261015 ZJH 写 BMP（对照）
    HalconCpp::HImage hoRead;   // 20261015 ZJH 读回
    const IoStat sReadPng = timeIt(nReps, [&] { hoRead.ReadImage(strPng.toStdString().c_str()); });   // 20261015 ZJH 读 PNG（选中一条看训练图）
    const IoStat sReadBmp = timeIt(nReps, [&] { hoRead.ReadImage(strBmp.toStdString().c_str()); });   // 20261015 ZJH 读 BMP（最近一张 NG 图常是 bmp）
    QString strMd5;   // 20261015 ZJH 指纹（防编译器省掉）
    const IoStat sMd5 = timeIt(nReps, [&] { strMd5 = quartz::vision::fileMd5(strBmp); });   // 20261015 ZJH 版本核对 / 登记版本时整份读算 MD5
    std::printf("== %-28s png %6.1f MB, bmp %6.1f MB | write png %8.1f / %8.1f ms | write bmp %7.1f / %7.1f | read png %7.1f / %7.1f | read bmp %7.1f / %7.1f | md5 bmp %7.1f / %7.1f\n",
                strLabel.toLatin1().constData(), QFileInfo(strPng).size() / 1.0e6, QFileInfo(strBmp).size() / 1.0e6,
                sWritePng.dMeanMs, sWritePng.dMaxMs, sWriteBmp.dMeanMs, sWriteBmp.dMaxMs, sReadPng.dMeanMs, sReadPng.dMaxMs,
                sReadBmp.dMeanMs, sReadBmp.dMaxMs, sMd5.dMeanMs, sMd5.dMaxMs);
    std::fflush(stdout);
    CHECK(!strMd5.isEmpty());   // 20261015 ZJH 真读到了
}

// 20261015 ZJH 一版：建模键快照（十来个键 + 一段 ROI JSON，像形状匹配的）、三个文件引用、一段回测摘要
quartz::vision::TemplateVersion benchVersion(int nV) {
    quartz::vision::TemplateVersion v;   // 20261015 ZJH 版本
    v.nVersion = nV;                     // 20261015 ZJH 号
    v.nTimeMs = 1760000000000LL + nV * 60000LL;   // 20261015 ZJH 时刻
    v.strUser = QStringLiteral("engineer");       // 20261015 ZJH 谁
    v.strNote = QStringLiteral("bench retrain");  // 20261015 ZJH 说明
    v.strKind = QStringLiteral("train");          // 20261015 ZJH 种类
    v.params = QVariantMap{{QStringLiteral("refImage"), QStringLiteral("models/st/ref_%1.png").arg(nV)}, {QStringLiteral("numLevels"), 0},
                           {QStringLiteral("angleStartDeg"), -180.0}, {QStringLiteral("angleExtentDeg"), 360.0}, {QStringLiteral("minScore"), 0.6},
                           {QStringLiteral("contrast"), 30}, {QStringLiteral("minContrast"), 10}, {QStringLiteral("polarity"), QStringLiteral("use_polarity")},
                           {QStringLiteral("maskFile"), QStringLiteral("models/st/mask_%1.hobj").arg(nV)},
                           {QStringLiteral("roi"), QStringLiteral("{\"type\":\"rect2\",\"row\":1024.5,\"col\":1224.5,\"phi\":0.0,\"len1\":300.0,\"len2\":200.0}")}};   // 20261015 ZJH 建模键
    v.files = {{QStringLiteral("models/st/ref_%1.png").arg(nV), QStringLiteral("0123456789abcdef0123456789abcdef")},
               {QStringLiteral("models/st/mask_%1.hobj").arg(nV), QStringLiteral("fedcba9876543210fedcba9876543210")},
               {QStringLiteral("models/st/model_%1.gshm").arg(nV), QStringLiteral("00112233445566778899aabbccddeeff")}};   // 20261015 ZJH 三个文件
    v.backtest = QJsonObject{{QStringLiteral("pass"), true}, {QStringLiteral("summary"), QStringLiteral("48/48 found, min score 0.82")}, {QStringLiteral("t"), 1.76e12}};   // 20261015 ZJH 回测摘要
    return v;   // 20261015 ZJH 一版
}
}   // namespace

// 20261015 ZJH Q12c-T1（设计 §1，裁定 Q12c-R1）：界面线程上那几类读写盘的耗时。模板状态轮询那一项：在临时 recipes 目录里按版本库的格式直接写 N 份 × V 版的清单
// （逐版追加要把整份清单重写 V 次，准备阶段就要写一两个 GB），然后量「逐份读一遍」——就是 5 s 轮询每一次在盘上做的事（templateStatusRows 另有一点内存活，量级小）
TEST_CASE("Q12c ui thread io bench: big image reads and writes, md5, version manifests and region files on the UI thread's disk paths" * doctest::skip()) {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    const int nReps = qEnvironmentVariableIsSet("QZ_BENCH_REPS") ? std::max(1, qEnvironmentVariableIntValue("QZ_BENCH_REPS")) : 5;   // 20261015 ZJH 每项重复次数
    QTemporaryDir dir;   // 20261015 ZJH 临时目录（系统临时盘，本地）
    REQUIRE(dir.isValid());
    std::printf("Q12c ui thread io bench: %d reps per item, temp dir on local disk\n", nReps);
    std::fflush(stdout);
    // ---------------------------------------------------------------- 大图
    benchImageIo(QStringLiteral("synthetic 5 MP (2448x2048)"), benchImage(2448, 2048), dir.path(), nReps);    // 20261015 ZJH 5 MP
    benchImageIo(QStringLiteral("synthetic 20 MP (5472x3648)"), benchImage(5472, 3648), dir.path(), nReps);   // 20261015 ZJH 20 MP
    const QString strReal = qEnvironmentVariable("QZ_BENCH_IMAGE");   // 20261015 ZJH 可选：一张真图
    if (!strReal.isEmpty()) {   // 20261015 ZJH 给了就按它再量一遍
        HalconCpp::HImage hoReal;   // 20261015 ZJH 真图
        hoReal.ReadImage(strReal.toStdString().c_str());
        Hlong nW = 0, nH = 0;   // 20261015 ZJH 尺寸
        hoReal.GetImageSize(&nW, &nH);
        benchImageIo(QStringLiteral("real %1x%2").arg(nW).arg(nH), hoReal, dir.path(), nReps);
    }
    // ---------------------------------------------------------------- 版本清单：N 份 × V 版，量逐份读一遍
    const QString strRecipes = QDir(dir.path()).filePath(QStringLiteral("recipes"));   // 20261015 ZJH 临时 recipes 目录
    for (int nVersions : {1, 50, 200}) {   // 20261015 ZJH 每份几版
        QJsonArray arrVersions;   // 20261015 ZJH 一份清单的版本数组（各份相同）
        for (int v = 1; v <= nVersions; ++v) arrVersions.append(benchVersion(v).toJson());   // 20261015 ZJH 逐版
        const QByteArray baManifest = QJsonDocument(QJsonObject{{QStringLiteral("entry"), QStringLiteral("st/node")}, {QStringLiteral("versions"), arrVersions},
                                                                {QStringLiteral("lastBacktest"), benchVersion(nVersions).backtest}}).toJson(QJsonDocument::Compact);   // 20261015 ZJH 清单内容
        for (int nEntries : {4, 16, 64}) {   // 20261015 ZJH 几份（= 方案里要训练的模板条目数）
            const QString strPrefix = QStringLiteral("bench_%1_%2").arg(nVersions).arg(nEntries);   // 20261015 ZJH 资产前缀（各组分开）
            const quartz::vision::TemplateVersionStore store(strRecipes, strPrefix);   // 20261015 ZJH 版本库
            for (int e = 0; e < nEntries; ++e) {   // 20261015 ZJH 按版本库的路径直接写
                const QString strPath = store.manifestPath(QStringLiteral("st"), QStringLiteral("node%1").arg(e));   // 20261015 ZJH 清单路径
                REQUIRE(QDir().mkpath(QFileInfo(strPath).absolutePath()));
                QFile f(strPath);   // 20261015 ZJH 写
                REQUIRE(f.open(QIODevice::WriteOnly));
                f.write(baManifest);
            }
            int nLoaded = 0;   // 20261015 ZJH 读到的版本数合计（防编译器省掉、核读对了）
            const IoStat sPoll = timeIt(nReps, [&] {
                nLoaded = 0;
                for (int e = 0; e < nEntries; ++e) {   // 20261015 ZJH 一次轮询：逐份读
                    QVector<quartz::vision::TemplateVersion> vec;   // 20261015 ZJH 版本表
                    QJsonObject last;                               // 20261015 ZJH 最近回测
                    QString strErr;                                 // 20261015 ZJH 原因
                    if (store.load(QStringLiteral("st"), QStringLiteral("node%1").arg(e), &vec, &last, &strErr)) nLoaded += static_cast<int>(vec.size());
                }
            });
            std::printf("== manifests %2d x %3d versions (%6.1f KB each) | one poll: %8.3f / %8.3f ms\n",
                        nEntries, nVersions, baManifest.size() / 1024.0, sPoll.dMeanMs, sPoll.dMaxMs);
            std::fflush(stdout);
            CHECK(nLoaded == nEntries * nVersions);   // 20261015 ZJH 每份都读全了
        }
    }
    // ---------------------------------------------------------------- 掩模区域文件
    const QString strRegion = QDir(dir.path()).filePath(QStringLiteral("mask.hobj"));   // 20261015 ZJH 区域文件
    HalconCpp::HRegion hoMask;   // 20261015 ZJH 一个像样的掩模（圆）
    hoMask.GenCircle(1024.0, 1224.0, 300.0);
    hoMask.WriteRegion(strRegion.toStdString().c_str());
    HalconCpp::HRegion hoRead;   // 20261015 ZJH 读回
    const IoStat sRegion = timeIt(std::max(nReps, 20), [&] { hoRead.ReadRegion(strRegion.toStdString().c_str()); });   // 20261015 ZJH 出一次图读一次（取值函数）
    std::printf("== mask region read (%5.1f KB) | %8.3f / %8.3f ms\n", QFileInfo(strRegion).size() / 1024.0, sRegion.dMeanMs, sRegion.dMaxMs);
    std::fflush(stdout);
    CHECK(hoRead.IsInitialized());
    // ---------------------------------------------------------------- 20261015 ZJH Q12c-T6 改后：拍快照（界面线程）与后台读（不带缓存 / 带缓存命中）
    quartz::vision::ToolRegistry registry;   // 20261015 ZJH 真插件注册表
    quartz::vision::PluginHost host;         // 20261015 ZJH 插件（作用域内常驻）
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    for (int nVersions : {50, 200}) {   // 20261015 ZJH 每份几版
        QJsonArray arrVersions;   // 20261015 ZJH 一份清单的版本数组
        for (int v = 1; v <= nVersions; ++v) arrVersions.append(benchVersion(v).toJson());
        const QByteArray baManifest = QJsonDocument(QJsonObject{{QStringLiteral("entry"), QStringLiteral("st/node")}, {QStringLiteral("versions"), arrVersions},
                                                                {QStringLiteral("lastBacktest"), benchVersion(nVersions).backtest}}).toJson(QJsonDocument::Compact);
        for (int nEntries : {16, 64}) {   // 20261015 ZJH 几条模板
            quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("bench"));   // 20261015 ZJH 一个工位 N 个形状匹配（训过）
            sol.extra.insert(QStringLiteral("assetDir"), QStringLiteral("after_%1_%2").arg(nVersions).arg(nEntries));   // 20261015 ZJH 各组分开目录
            quartz::vision::StationDef st;
            st.strName = QStringLiteral("st");
            quartz::vision::FlowNode src;
            src.strName = QStringLiteral("src");
            src.strType = QStringLiteral("ImageSource");
            st.flow.nodes << src;
            for (int e = 0; e < nEntries; ++e) {
                quartz::vision::FlowNode n;
                n.strName = QStringLiteral("node%1").arg(e);
                n.strType = QStringLiteral("ShapeMatch");
                n.params.set(QStringLiteral("refImage"), QStringLiteral("models/st/ref_%1.png").arg(e));
                st.flow.nodes << n;
                st.flow.edges << quartz::vision::FlowEdge{QStringLiteral("src"), n.strName};
            }
            sol.stations.push_back(st);
            const quartz::vision::TemplateVersionStore store(strRecipes, quartz::vision::assetPrefixOf(sol));   // 20261015 ZJH 这一组的版本库
            const QDateTime dtOld = QDateTime::currentDateTimeUtc().addSecs(-120);   // 20261015 ZJH 两分钟前（缓存不信 3 s 内的新文件）
            for (int e = 0; e < nEntries; ++e) {   // 20261015 ZJH 按条目文件键直接写清单、修改时间拨老
                const QString strPath = store.manifestPath(QStringLiteral("st"), QStringLiteral("node%1").arg(e));
                REQUIRE(QDir().mkpath(QFileInfo(strPath).absolutePath()));
                QFile f(strPath);
                REQUIRE(f.open(QIODevice::WriteOnly));
                f.write(baManifest);
                REQUIRE(f.setFileTime(dtOld, QFileDevice::FileModificationTime));
            }
            quartz::ui::TemplateStatusSnapshot snap;   // 20261015 ZJH 快照
            const IoStat sSnap = timeIt(nReps, [&] { snap = quartz::ui::templateStatusSnapshot(sol, registry, strRecipes, -1); });   // 20261015 ZJH 界面线程只剩这个
            REQUIRE(snap.vecItems.size() == nEntries);
            QVector<quartz::ui::TemplateStatusRow> vecRows;   // 20261015 ZJH 行
            const IoStat sCold = timeIt(nReps, [&] { vecRows = quartz::ui::templateStatusRead(snap, nullptr); });   // 20261015 ZJH 不带缓存（= 改前那一次轮询的读盘）
            quartz::ui::TemplateManifestCache cache;   // 20261015 ZJH 缓存
            vecRows = quartz::ui::templateStatusRead(snap, &cache);   // 20261015 ZJH 先读一遍填满
            const int nParsesFilled = cache.parseCount();             // 20261015 ZJH 填满时解析了几份
            const IoStat sWarm = timeIt(nReps, [&] { vecRows = quartz::ui::templateStatusRead(snap, &cache); });   // 20261015 ZJH 带缓存、全命中（改后的常态：只看戳）
            std::printf("== after %2d x %3d versions | UI thread snapshot: %7.3f / %7.3f ms | background read cold: %8.3f / %8.3f ms | warm cache: %7.3f / %7.3f ms\n",
                        nEntries, nVersions, sSnap.dMeanMs, sSnap.dMaxMs, sCold.dMeanMs, sCold.dMaxMs, sWarm.dMeanMs, sWarm.dMaxMs);
            std::fflush(stdout);
            CHECK(nParsesFilled == nEntries);              // 20261015 ZJH 填满时每份解析一次
            CHECK(cache.parseCount() == nParsesFilled);    // 20261015 ZJH 命中时一份都不再解析
            REQUIRE(vecRows.size() == nEntries);
            CHECK(vecRows.first().nOnline == 0);            // 20261015 ZJH 清单里的建模键与方案不同：训练过、没登记（读到了、判对了）
            CHECK_FALSE(vecRows.first().strBacktest.isEmpty());   // 20261015 ZJH 最近一次回测读到了
        }
    }
}
