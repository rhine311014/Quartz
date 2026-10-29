// 20260913 ZJH 宿主接口。测试策略见计划文档「测试策略」一节：
// 本测试进程的 main() 创建了 QCoreApplication，所以**同进程只能测拒绝路径**；
// 正常路径由 quartz_host_probe.exe 子进程覆盖——那个探针同时就是要交付的 C++ 示例，
// 一份代码两用，不会出现「示例与用例各写一套、其中一套过时」
#include <doctest/doctest.h>
#include "quartz_host.h"
#include <QByteArray>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QImage>
#include <QRegularExpression>
#include <QString>
#include <QTemporaryDir>   // 20260926 ZJH 探针的临时根目录（活到进程退出）
#include <QUuid>
#include <functional>      // 20260929 ZJH 规范审查 P0-2：runProbeEnv 的环境改写回调

TEST_CASE("宿主接口：版本号取得到，且缓冲不足时不写一个字节") {
    // 20260913 ZJH cap = 0 探长度：这是本接口所有字符串出参的通用用法
    const int nNeed = qz_version(nullptr, 0);
    REQUIRE(nNeed > 1);

    char small[2] = {'\x7F', '\x7F'};
    CHECK(qz_version(small, 1) == nNeed);   // 仍返回所需长度
    // 20260913 ZJH 关键：缓冲不够时**一个字节都不许写**。截断写入会让上位机拿到半截字符串
    CHECK(small[0] == '\x7F');
    CHECK(small[1] == '\x7F');

    QByteArray buf(nNeed, '\0');
    CHECK(qz_version(buf.data(), nNeed) == nNeed);
    CHECK(qstrlen(buf.constData()) == static_cast<uint>(nNeed - 1));
}

TEST_CASE("宿主接口：本进程已有 Qt 应用实例时，qz_create 明确拒绝而不是硬闯") {
    // 20260913 ZJH 本测试进程的 main() 建了 QCoreApplication，这一条天然覆盖。
    // 硬闯的后果是崩在 Qt 深处，栈完全没有指向性——现场根本查不出是「不能同进程加载」
    REQUIRE(QCoreApplication::instance() != nullptr);

    char err[512] = {0};
    QzInstance* p = qz_create(nullptr, err, sizeof(err));
    CHECK(p == nullptr);
    CHECK(QString::fromUtf8(err).contains(QString::fromUtf8("Qt")));
}

namespace {

QString probeExe() {
    return QCoreApplication::applicationDirPath() + QStringLiteral("/quartz_host_probe.exe");
}

// 20260913 ZJH root 原先直接指向测试程序自己的目录（plugins/tools 都已经摆在那儿了）。
// 20260926 ZJH **改成临时根**：宿主把日志、审计、资产都放在 root 下，root 指着 exe 旁边就等于指着用户现场那套——
// 每跑一次测试，探针子进程改参数那一步就往用户的 logs/audit.log 塞一条「未登录 | 参数 工位1/浓淡.valueMax -> 10」
// （09-25 一天记了四条），事后查「谁改了配方」会被它带偏。临时根只摆探针方案要的两个算子插件
// （与 TestHeadless 同一做法；插件自己的依赖 quartz_abi.dll 等按 exe 目录解析，不用拷），相机目录留空——
// 方案里的 Sim1 是内建仿真相机，不走相机插件。进程内建一次、活到退出（QTemporaryDir 析构时自动删）
QString testRoot() {
    static const QString s_strRoot = [] {
        static QTemporaryDir s_dir;
        const QString strRoot = s_dir.isValid() ? s_dir.path() : QDir::tempPath() + QStringLiteral("/qz_hostroot_fallback");
        for (const char* szSub : {"plugins/tools", "plugins/cameras", "recipes", "logs"}) QDir().mkpath(strRoot + QLatin1Char('/') + QLatin1String(szSub));
        const QString strBin = QCoreApplication::applicationDirPath();
        for (const char* szDll : {"quartz_tool_imagesource.dll", "quartz_tool_gray.dll"}) {
            // 拷不成不在这里断言（不在用例上下文里）：探针会因为缺算子而 OPEN=fail，用例当场红，原因在它的输出里
            QFile::copy(strBin + QStringLiteral("/plugins/tools/") + QLatin1String(szDll),
                        strRoot + QStringLiteral("/plugins/tools/") + QLatin1String(szDll));
        }
        return strRoot;
    }();
    return s_strRoot;
}

// 20260913 ZJH 造一个**最小但真实**的方案：一台仿真相机 + 一个图像源节点 + 软触发。
// 结构照 recipes/default.json 的真实 schema（trigger 是对象不是字符串），
// 但**不引用 ${HALCONEXAMPLES}** —— 用仿真相机自己产的合成图，用例不依赖 HALCON 示例图是否装了。
// 只装一个节点是有意的：本组用例验的是方案与启停，不该被匹配、卡尺那些算法的行为牵扯
QString writeMinimalRecipe(const QString& strDir) {
    QJsonObject cam;                       // 不写 folder 即合成图案模式
    cam.insert(QStringLiteral("fps"), 20);
    QJsonObject cameras;
    cameras.insert(QStringLiteral("Sim1"), cam);

    QJsonObject nodeSrc;
    nodeSrc.insert(QStringLiteral("name"), QString::fromUtf8("图像源"));
    nodeSrc.insert(QStringLiteral("type"), QStringLiteral("ImageSource"));
    QJsonObject srcParams;
    srcParams.insert(QStringLiteral("toGray"), true);
    nodeSrc.insert(QStringLiteral("params"), srcParams);

    // 20260913 ZJH 挂一个浓淡检测：它的参数**全部有可用缺省**（ROI rect1 60..140、统计量 mean、
    // 上下限不限、上游默认就是「图像源.image」），所以 params 留空即可跑。
    // 加它是为了让方案产出**真实的检查项与叠加**——只有图像源的话，
    // qz_item 与后面烧叠加图的用例都没有东西可照
    QJsonObject nodeGray;
    nodeGray.insert(QStringLiteral("name"), QString::fromUtf8("浓淡"));
    nodeGray.insert(QStringLiteral("type"), QStringLiteral("Gray"));
    nodeGray.insert(QStringLiteral("params"), QJsonObject{});

    QJsonObject edge;
    edge.insert(QStringLiteral("from"), QString::fromUtf8("图像源"));
    edge.insert(QStringLiteral("to"), QString::fromUtf8("浓淡"));

    QJsonObject flow;
    flow.insert(QStringLiteral("nodes"), QJsonArray{nodeSrc, nodeGray});
    flow.insert(QStringLiteral("edges"), QJsonArray{edge});

    QJsonObject trigger;
    trigger.insert(QStringLiteral("mode"), QStringLiteral("Software"));
    trigger.insert(QStringLiteral("timeoutMs"), 500);

    QJsonObject station;
    station.insert(QStringLiteral("name"), QString::fromUtf8("工位1"));
    station.insert(QStringLiteral("executor"), QStringLiteral("local"));
    station.insert(QStringLiteral("cameras"), QJsonArray{QStringLiteral("Sim1")});
    station.insert(QStringLiteral("trigger"), trigger);
    station.insert(QStringLiteral("flow"), flow);

    QJsonObject sol;
    sol.insert(QStringLiteral("version"), 1);
    sol.insert(QStringLiteral("name"), QStringLiteral("probe"));
    sol.insert(QStringLiteral("cameras"), cameras);
    sol.insert(QStringLiteral("stations"), QJsonArray{station});
    sol.insert(QStringLiteral("comm"), QJsonObject{});
    sol.insert(QStringLiteral("assets"), QJsonObject{});

    const QString strPath = strDir + QStringLiteral("/probe.json");
    QFile         f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(sol).toJson());
    return strPath;
}

// 20260913 ZJH 生成一张**内容已知**的灰度图并写成 png，再造一个走文件夹回放的方案。
// 为什么要已知内容：取图的两种典型缺陷——「行间距按宽度算」与「彩色图只拷第一个平面」——
// 字节数都是对的，只有内容不对。用纯色图照不出行间距错（每行都一样），
// 所以这里刻意用**双向梯度**：错一行就会让校验和变掉
constexpr int kImgW = 64;
constexpr int kImgH = 48;

int gradientPixel(int nRow, int nCol) { return (nRow * 7 + nCol * 3) % 256; }

long long expectedGradientSum() {
    long long nSum = 0;
    for (int r = 0; r < kImgH; ++r)
        for (int c = 0; c < kImgW; ++c) nSum += gradientPixel(r, c);
    return nSum;
}

QString writeFolderRecipe(const QString& strDir) {
    const QString strImages = strDir + QStringLiteral("/images");
    REQUIRE(QDir().mkpath(strImages));

    QImage img(kImgW, kImgH, QImage::Format_Grayscale8);
    for (int r = 0; r < kImgH; ++r) {
        uchar* pLine = img.scanLine(r);
        for (int c = 0; c < kImgW; ++c) pLine[c] = static_cast<uchar>(gradientPixel(r, c));
    }
    REQUIRE(img.save(strImages + QStringLiteral("/grad.png")));

    QJsonObject cam;
    cam.insert(QStringLiteral("folder"), strImages);   // 20260913 ZJH 非空即回放模式，图幅由第一张图决定
    cam.insert(QStringLiteral("fps"), 20);
    cam.insert(QStringLiteral("loop"), true);
    QJsonObject cameras;
    cameras.insert(QStringLiteral("Sim1"), cam);

    QJsonObject nodeSrc;
    nodeSrc.insert(QStringLiteral("name"), QString::fromUtf8("图像源"));
    nodeSrc.insert(QStringLiteral("type"), QStringLiteral("ImageSource"));
    QJsonObject srcParams;
    srcParams.insert(QStringLiteral("toGray"), true);
    nodeSrc.insert(QStringLiteral("params"), srcParams);

    QJsonObject flow;
    flow.insert(QStringLiteral("nodes"), QJsonArray{nodeSrc});
    flow.insert(QStringLiteral("edges"), QJsonArray{});

    QJsonObject trigger;
    trigger.insert(QStringLiteral("mode"), QStringLiteral("Software"));
    trigger.insert(QStringLiteral("timeoutMs"), 500);

    QJsonObject station;
    station.insert(QStringLiteral("name"), QString::fromUtf8("工位1"));
    station.insert(QStringLiteral("executor"), QStringLiteral("local"));
    station.insert(QStringLiteral("cameras"), QJsonArray{QStringLiteral("Sim1")});
    station.insert(QStringLiteral("trigger"), trigger);
    station.insert(QStringLiteral("flow"), flow);

    QJsonObject sol;
    sol.insert(QStringLiteral("version"), 1);
    sol.insert(QStringLiteral("name"), QStringLiteral("probeFolder"));
    sol.insert(QStringLiteral("cameras"), cameras);
    sol.insert(QStringLiteral("stations"), QJsonArray{station});
    sol.insert(QStringLiteral("comm"), QJsonObject{});
    sol.insert(QStringLiteral("assets"), QJsonObject{});

    const QString strPath = strDir + QStringLiteral("/folder.json");
    QFile         f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(sol).toJson());
    return strPath;
}

struct Run {
    int     nExit = -1;
    QString strOut;
};

Run runProbe(const QStringList& args) {
    QProcess proc;
    proc.setProgram(probeExe());
    proc.setArguments(args);
    proc.start();
    Run r;
    // 20260913 ZJH 60 秒：HALCON 自检加二十来个插件的加载在冷启动的机器上要十几秒。
    // 等不到就让 nExit 停在 -1，断言那边会报出来，不会静默当成通过
    if (!proc.waitForStarted(5000) || !proc.waitForFinished(60000)) {
        proc.kill();
        proc.waitForFinished(2000);
        return r;
    }
    r.nExit  = proc.exitCode();
    r.strOut = QString::fromUtf8(proc.readAllStandardOutput());
    return r;
}

// 20260929 ZJH 规范审查 P0-2 / P0-7：同 runProbe，但子进程的环境变量由调用方改（删掉 QT_QPA_* / 设测试钩子），等待上限可调
Run runProbeEnv(const QStringList& args, const std::function<void(QProcessEnvironment&)>& fnEnv, int nWaitMs = 60000) {
    QProcess proc;
    proc.setProgram(probeExe());
    proc.setArguments(args);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();   // 从测试进程的环境起步
    if (fnEnv) fnEnv(env);
    proc.setProcessEnvironment(env);
    proc.start();
    Run r;
    if (!proc.waitForStarted(5000) || !proc.waitForFinished(nWaitMs)) {
        proc.kill();
        proc.waitForFinished(2000);
        r.strOut = QString::fromUtf8(proc.readAllStandardOutput());   // 超时也把已有输出带回去，断言时看得到卡在哪
        return r;
    }
    r.nExit  = proc.exitCode();
    r.strOut = QString::fromUtf8(proc.readAllStandardOutput());
    return r;
}

// 20260913 ZJH 每个用例自己的临时目录，用完删干净
struct TempDir {
    QString str;
    TempDir()
        : str(QDir::tempPath() + QStringLiteral("/qz_host_")
              + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(str);
    }
    ~TempDir() { QDir(str).removeRecursively(); }
};

}   // namespace

TEST_CASE("宿主接口：探针子进程能创建、开方案、启停") {
    REQUIRE(QFile::exists(probeExe()));
    TempDir      dir;
    const QString strRecipe = writeMinimalRecipe(dir.str);

    const Run r = runProbe({testRoot(), strRecipe});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    CHECK(r.strOut.contains(QStringLiteral("CREATE=ok")));
    CHECK(r.strOut.contains(QStringLiteral("OPEN=ok")));
    // 20260913 ZJH 方案路径要原样回得出来：换型之后上位机靠它确认「现在跑的是哪一份」
    CHECK(r.strOut.contains(QStringLiteral("RECIPE=") + strRecipe));
    CHECK(r.strOut.contains(QString::fromUtf8("STATIONS=工位1")));
    CHECK(r.strOut.contains(QStringLiteral("START=ok RUNNING=1")));
    CHECK(r.strOut.contains(QStringLiteral("STOP=ok RUNNING=0")));
    CHECK(r.strOut.contains(QStringLiteral("DESTROY=ok")));
}

// 20260929 ZJH 规范审查 P0-7：宿主 DLL 原来在上位机进程里 qputenv("QT_QPA_PLATFORM", "offscreen")——环境变量是进程级的，
// 上位机随后起的子进程（它自己若也是 Qt 程序更糟）全被带成 offscreen。平台参数改走 QGuiApplication 的命令行参数
TEST_CASE("宿主接口 规范审查 P0-7: 建实例不改上位机进程的环境变量，平台照样是 offscreen") {
    REQUIRE(QFile::exists(probeExe()));
    TempDir       dir;
    const QString strRecipe = writeMinimalRecipe(dir.str);
    const Run r = runProbeEnv({testRoot(), strRecipe, QStringLiteral("--print-qpa-env")}, [](QProcessEnvironment& env) {
        env.remove(QStringLiteral("QT_QPA_PLATFORM"));               // 上位机本来没设
        env.remove(QStringLiteral("QT_QPA_PLATFORM_PLUGIN_PATH"));
    });
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);                                            // 没了环境变量照样起得来、跑得完
    CHECK(r.strOut.contains(QStringLiteral("CREATE=ok")));
    CHECK(r.strOut.contains(QStringLiteral("QPA_ENV QT_QPA_PLATFORM CRT=<unset> OS=<unset>")));
    CHECK(r.strOut.contains(QStringLiteral("QPA_ENV QT_QPA_PLATFORM_PLUGIN_PATH CRT=<unset> OS=<unset>")));
}

// 20260929 ZJH 规范审查 P0-2：启动等不到就 detach 线程、随即释放实例——线程若只是慢（授权检查卡在加密狗自锁上），
// 醒来会写已释放的内存，再起一套事件循环常驻不退，之后的重试永远被「本进程已存在 Qt 应用实例」拒绝（原因还误导人）。
// 用例：上限收到 1.5 s、第一次启动拖 4 s（只 Debug 构建有这个钩子），第一次必超时；之后重试要在慢线程收尾后成功
TEST_CASE("宿主接口 规范审查 P0-2: 启动超时后慢线程自己收尾，不写已释放内存；重试说清原因并最终成功") {
#if defined(_DEBUG)
    REQUIRE(QFile::exists(probeExe()));
    const Run r = runProbeEnv({testRoot(), QStringLiteral("unused.json"), QStringLiteral("--retry-after-timeout")},
                              [](QProcessEnvironment& env) {
                                  env.insert(QStringLiteral("QZ_HOST_START_TIMEOUT_MS"), QStringLiteral("1500"));
                                  env.insert(QStringLiteral("QZ_HOST_TEST_START_DELAY_MS"), QStringLiteral("4000"));
                              },
                              90000);
    INFO(r.strOut.toStdString());
    CHECK(r.strOut.contains(QStringLiteral("CREATE1=fail")));
    CHECK(r.strOut.contains(QStringLiteral("超时")));
    CHECK(r.strOut.contains(QStringLiteral("CREATE2=ok")));        // 慢线程收尾之后重试成功
    CHECK(r.strOut.contains(QStringLiteral("DESTROY2=ok")));
    CHECK_FALSE(r.strOut.contains(QStringLiteral("已存在 Qt 应用实例")));   // 不再报误导人的原因
    CHECK(r.nExit == 0);
#else
    MESSAGE("慢启动钩子只编进 Debug 构建，Release 下跳过");
#endif
}

TEST_CASE("宿主接口：坏方案路径要失败并给出原因") {
    REQUIRE(QFile::exists(probeExe()));
    const Run r = runProbe({testRoot(), QStringLiteral("Z:/no/such/recipe.json")});
    INFO(r.strOut.toStdString());
    // 20260913 ZJH 退出码 4 是探针为「开方案失败」定的。判它而不只判输出里有 fail，
    // 是因为上位机的批处理脚本常常只看退出码
    CHECK(r.nExit == 4);
    CHECK(r.strOut.contains(QStringLiteral("OPEN=fail")));
    // 20260913 ZJH 原因不能是空的——「打不开」三个字帮不上现场，得说清是哪个文件
    CHECK(r.strOut.trimmed().endsWith(QStringLiteral("OPEN=fail")) == false);
}

TEST_CASE("宿主接口：触发后能拉到结果与检查项") {
    REQUIRE(QFile::exists(probeExe()));
    TempDir       dir;
    const QString strRecipe = writeMinimalRecipe(dir.str);

    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--trigger"), QStringLiteral("3")});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    // 20260913 ZJH 三次触发要拿到三条结果。poll 自带超时等待，所以这一条与机器快慢无关
    CHECK(r.strOut.count(QStringLiteral("RESULT=")) == 3);
    CHECK(r.strOut.contains(QString::fromUtf8("station=工位1")));
    // 20260913 ZJH 检查项要真的取得出来。只判 RESULT 行数的话，item_count 恒为 0 也照样通过——
    // 那正好是「显示包忘了接上」这种缺陷的样子
    CHECK(r.strOut.contains(QString::fromUtf8("ITEM=0 node=浓淡")));
    CHECK_FALSE(r.strOut.contains(QStringLiteral("ITEM=0 fail")));
    // 20260913 ZJH run_id 严格递增，从 1 起
    CHECK(r.strOut.contains(QStringLiteral("RESULT=1 ")));
    CHECK(r.strOut.contains(QStringLiteral("RESULT=3 ")));
}

TEST_CASE("宿主接口：队列满时丢最旧，且此后仍能继续出结果") {
    REQUIRE(QFile::exists(probeExe()));
    TempDir       dir;
    const QString strRecipe = writeMinimalRecipe(dir.str);

    // 20260913 ZJH 连触 8 次一次都不 poll，队列容量 4
    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--flood"), QStringLiteral("8")});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);

    // 20260913 ZJH 断言**不写死「首条是第 5 条」**：那要求 8 次触发全部产出记录，
    // 而上游的工位帧队列本身也是定长丢最旧的，一次丢帧就会让那个数变成 4 或 6，
    // 用例会变成假红。改判三件对「丢最旧」这件事本身成立的事——
    // 只要产出多于 4 条记录，下面三条恒成立：
    //   ① 排空恰好排出容量那么多条（多一条都不行，否则就是没限住）；
    //   ② 首条的 run_id **大于 1**（若策略写反成丢最新，首条必然是 1）；
    //   ③ 排出来的是连续的一段（末 − 首 = 3），说明挤掉的是一头而不是随机挑
    const QRegularExpression re(QStringLiteral(
        R"(FLOOD_DRAINED=(\d+) FLOOD_FIRST=(\d+) FLOOD_LAST=(\d+))"));
    const QRegularExpressionMatch m = re.match(r.strOut);
    REQUIRE(m.hasMatch());
    const int nDrained = m.captured(1).toInt();
    const int nFirst   = m.captured(2).toInt();
    const int nLast    = m.captured(3).toInt();
    CHECK(nDrained == 4);
    CHECK(nFirst > 1);
    CHECK(nLast - nFirst == 3);

    // 20260913 ZJH 灌满之后还能出结果——这条才是丢最旧策略存在的理由：
    // 上位机拉得慢只该丢结果，绝不该把采集侧饿死
    CHECK(r.strOut.contains(QStringLiteral("FLOOD_AFTER=ok")));
}
TEST_CASE("宿主接口：取原图，尺寸、字节数与内容都对得上") {
    REQUIRE(QFile::exists(probeExe()));
    TempDir       dir;
    const QString strRecipe = writeFolderRecipe(dir.str);

    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--trigger"), QStringLiteral("1"),
                            QStringLiteral("--image"), QStringLiteral("raw")});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    // 20260913 ZJH 图幅由回放的第一张图决定，所以是 64×48 单通道
    CHECK(r.strOut.contains(QStringLiteral("IMAGE_RAW=64x48x1 stride=64 bytes=3072")));
    // 20260913 ZJH 字节数**与内容**都判。只判字节数的话，行间距按宽度算的错照样通过——
    // 那种错在小图上看不出来、在大图上整幅斜着花掉
    CHECK(r.strOut.contains(QStringLiteral("IMAGE_RAW_COPIED=3072 sum=")
                            + QString::number(expectedGradientSum())));
}

TEST_CASE("宿主接口：release 之后再取图与取检查项都报找不到，而不是崩") {
    REQUIRE(QFile::exists(probeExe()));
    TempDir       dir;
    const QString strRecipe = writeFolderRecipe(dir.str);

    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--trigger"), QStringLiteral("1"),
                            QStringLiteral("--use-after-release")});
    INFO(r.strOut.toStdString());
    // 20260913 ZJH 退出码为 0 本身就是判据的一半：崩了的话这里不会是 0。
    // 上位机把 run_id 存进变量过一会儿再用，是最自然不过的写法，绝不能因此崩
    CHECK(r.nExit == 0);
    CHECK(r.strOut.contains(QStringLiteral("AFTER_RELEASE=-4")));        // QZ_ERR_NOT_FOUND
    CHECK(r.strOut.contains(QStringLiteral("AFTER_RELEASE_ITEM=-4")));
}
TEST_CASE("宿主接口：显示图恒三通道，且与原图内容不同（叠加真的烧上去了）") {
    REQUIRE(QFile::exists(probeExe()));
    TempDir       dir;
    const QString strRecipe = writeMinimalRecipe(dir.str);   // 带浓淡节点，会产生 ROI 叠加

    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--trigger"), QStringLiteral("1"),
                            QStringLiteral("--image"), QStringLiteral("both")});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    // 20260913 ZJH 仿真相机合成图是 640×480；原图单通道，显示图恒三通道，都紧凑排列
    CHECK(r.strOut.contains(QStringLiteral("IMAGE_RAW=640x480x1 stride=640 bytes=307200")));
    CHECK(r.strOut.contains(QStringLiteral("IMAGE_DISPLAY=640x480x3 stride=1920 bytes=921600")));

    // 20260913 ZJH 关键的一条：**显示图的和不等于原图和的三倍**。
    // 灰度铺成三通道恰好是三倍，所以差出来的部分只可能是烧上去的叠加。
    // 浓淡节点会画一个 ROI 框，这一条就是「叠加真的烧进去了」的存在证明；
    // 少了它，实现里把原图原样交出去也照样通过
    const QRegularExpression reRaw(QStringLiteral(R"(IMAGE_RAW_COPIED=\d+ sum=(\d+))"));
    const QRegularExpression reDsp(QStringLiteral(R"(IMAGE_DISPLAY_COPIED=\d+ sum=(\d+))"));
    const QRegularExpressionMatch mRaw = reRaw.match(r.strOut);
    const QRegularExpressionMatch mDsp = reDsp.match(r.strOut);
    REQUIRE(mRaw.hasMatch());
    REQUIRE(mDsp.hasMatch());
    const qint64 nRawSum = mRaw.captured(1).toLongLong();
    const qint64 nDspSum = mDsp.captured(1).toLongLong();
    CHECK(nRawSum > 0);
    CHECK(nDspSum != nRawSum * 3);
}

TEST_CASE("宿主接口：同一条结果，原图与显示图的字节数按通道数成整数倍") {
    // 20260913 ZJH 灰度原图与三通道显示图并排要一次，照的是「显示图不是把原图原样交出去」。
    // 只判显示图自己的话，实现里偷懒直接返回原图缓冲也能过——那时叠加一笔都没画上
    REQUIRE(QFile::exists(probeExe()));
    TempDir       dir;
    const QString strRecipe = writeFolderRecipe(dir.str);   // 64×48 单通道梯度图

    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--trigger"), QStringLiteral("1"),
                            QStringLiteral("--image"), QStringLiteral("display")});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    CHECK(r.strOut.contains(QStringLiteral("IMAGE_DISPLAY=64x48x3 stride=192 bytes=9216")));

    // 20260913 ZJH 这张方案里没有会画叠加的节点（只有图像源），所以显示图就是灰度铺成三通道：
    // 每个像素三个分量同值，和恰好是原图的三倍。这一条同时钉住了「灰度铺开」这段没写错——
    // 只拷一个分量的话和只有三分之一
    CHECK(r.strOut.contains(QStringLiteral("IMAGE_DISPLAY_COPIED=9216 sum=")
                            + QString::number(expectedGradientSum() * 3)));
}
TEST_CASE("宿主接口：在线改判定上限后，下一轮结果的判定随之翻转") {
    // 20260913 ZJH 走的是完整的 setParam 热更新链（校验 → 回显修正 → 转给工位实例 → 下一轮生效），
    // 不是只把值存起来。断言**判定真的翻了**，而不是「set 返回了 0」——
    // 后者在「悄悄存下一个算子不读的键」这种缺陷下照样通过
    REQUIRE(QFile::exists(probeExe()));
    TempDir       dir;
    const QString strRecipe = writeMinimalRecipe(dir.str);

    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--param-flip")});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    // 20260913 ZJH 浓淡节点上限缺省是 1e9（不限），所以先是合格
    CHECK(r.strOut.contains(QStringLiteral("OK_BEFORE=1")));
    CHECK(r.strOut.contains(QStringLiteral("PARAM_SET=0")));   // QZ_OK
    // 20260913 ZJH 上限压到 10（灰度均值约 49），同一台相机同样的图，判定必须变成不合格
    CHECK(r.strOut.contains(QStringLiteral("OK_AFTER=0")));
    // 20260913 ZJH 改之前读得回当前值——上位机的参数界面开机时要用它填初值
    CHECK_FALSE(r.strOut.contains(QStringLiteral("PARAM_BEFORE=<fail>")));
}

TEST_CASE("宿主接口：改不存在的工位、节点或参数键一律报找不到") {
    REQUIRE(QFile::exists(probeExe()));
    TempDir       dir;
    const QString strRecipe = writeMinimalRecipe(dir.str);

    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--param-bad")});
    INFO(r.strOut.toStdString());
    CHECK(r.nExit == 0);
    // 20260913 ZJH 三种写错名字的方式都必须是 QZ_ERR_NOT_FOUND（-4），不能是「成功」。
    // 键名写错却返回成功，会把一个算子根本不读的键存进方案——
    // 上位机看到的是「设置成功了但没生效」，是最难查的一类
    CHECK(r.strOut.contains(QStringLiteral("PARAM_BAD_NODE=-4")));
    CHECK(r.strOut.contains(QStringLiteral("PARAM_BAD_KEY=-4")));
    CHECK(r.strOut.contains(QStringLiteral("PARAM_BAD_STATION=-4")));
    CHECK(r.strOut.contains(QStringLiteral("PARAM_GET_BAD_KEY=-4")));
}

namespace {

// 20261029 ZJH 审核 A4-4：一台 4096×4096 合成图的仿真相机 + 图像源 + 软触发。图要大：一次整幅拷 16 MB 才量得出锁被占了多久；
// poolBlocks 显式给 2（池块数 = 2 + 公式加数），免得 16 MB 的块按缺省数目白占几百 MB
QString writeBigImageRecipe(const QString& strDir) {
    QJsonObject cam;                                       // 20261029 ZJH 不写 folder 即合成图案模式
    cam.insert(QStringLiteral("fps"), 20);
    cam.insert(QStringLiteral("width"), 4096);
    cam.insert(QStringLiteral("height"), 4096);
    cam.insert(QStringLiteral("poolBlocks"), 2);
    QJsonObject cameras;                                   // 20261029 ZJH 相机段
    cameras.insert(QStringLiteral("Sim1"), cam);

    QJsonObject nodeSrc;                                   // 20261029 ZJH 只装一个图像源：本用例只量取原图
    nodeSrc.insert(QStringLiteral("name"), QString::fromUtf8("图像源"));
    nodeSrc.insert(QStringLiteral("type"), QStringLiteral("ImageSource"));
    nodeSrc.insert(QStringLiteral("params"), QJsonObject{});

    QJsonObject flow;                                      // 20261029 ZJH 流程
    flow.insert(QStringLiteral("nodes"), QJsonArray{nodeSrc});
    flow.insert(QStringLiteral("edges"), QJsonArray{});

    QJsonObject trigger;                                   // 20261029 ZJH 软触发
    trigger.insert(QStringLiteral("mode"), QStringLiteral("Software"));
    trigger.insert(QStringLiteral("timeoutMs"), 2000);

    QJsonObject station;                                   // 20261029 ZJH 一个工位
    station.insert(QStringLiteral("name"), QString::fromUtf8("工位1"));
    station.insert(QStringLiteral("executor"), QStringLiteral("local"));
    station.insert(QStringLiteral("cameras"), QJsonArray{QStringLiteral("Sim1")});
    station.insert(QStringLiteral("trigger"), trigger);
    station.insert(QStringLiteral("flow"), flow);

    QJsonObject sol;                                       // 20261029 ZJH 整份方案
    sol.insert(QStringLiteral("version"), 1);
    sol.insert(QStringLiteral("name"), QStringLiteral("probeBig"));
    sol.insert(QStringLiteral("cameras"), cameras);
    sol.insert(QStringLiteral("stations"), QJsonArray{station});
    sol.insert(QStringLiteral("comm"), QJsonObject{});
    sol.insert(QStringLiteral("assets"), QJsonObject{});

    const QString strPath = strDir + QStringLiteral("/big.json");   // 20261029 ZJH 方案文件
    QFile         f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(sol).toJson());
    return strPath;   // 20261029 ZJH 交回路径
}

}   // namespace

// 20261029 ZJH 审核 A4-4：qz_image_copy(RAW) 原来在结果队列锁里整幅拷像素——工位线程发布结果（入队）拿的是同一把锁，
// 被挡几毫秒到几十毫秒，节拍抖动。探针让一个线程不停取原图、主线程同时反复调 qz_item（同一把锁，替工位线程入队量等待）。
// 修复后锁里只取帧指针：qz_item 等待的中位数应远小于一次拷图；修复前它约等于大半次拷图
TEST_CASE("审核 A4-4 宿主接口：取原图不在结果队列锁里整幅拷像素——同时来的 qz_item（同一把锁）几乎不等") {
    REQUIRE(QFile::exists(probeExe()));
    TempDir       dir;                                     // 20261029 ZJH 本用例的临时目录
    const QString strRecipe = writeBigImageRecipe(dir.str);
    const Run r = runProbe({testRoot(), strRecipe, QStringLiteral("--raw-lock")});
    INFO(r.strOut.toStdString());
    REQUIRE(r.nExit == 0);
    const QRegularExpression re(QStringLiteral("RAWLOCK=ok copies=(\\d+) copy_avg_us=(\\d+) wait_median_us=(\\d+) wait_max_us=(\\d+)"));
    const QRegularExpressionMatch m = re.match(r.strOut);   // 20261029 ZJH 探针打的那一行
    REQUIRE(m.hasMatch());
    const long long nCopyAvgUs = m.captured(2).toLongLong();   // 20261029 ZJH 一次整幅拷图平均多久
    const long long nMedianUs = m.captured(3).toLongLong();    // 20261029 ZJH qz_item 等待的中位数
    INFO("copy_avg_us = ", nCopyAvgUs, ", wait_median_us = ", nMedianUs);
    // 20261029 ZJH 一次拷图至少 0.2 ms，下面的比较才有意义（本机 Debug 实测 16 MB 一次约 830 µs，要 80 GB/s 才拷得进 0.2 ms）
    REQUIRE(nCopyAvgUs >= 200);
    // 20261029 ZJH 修复前实测：中位数 15825 µs（拷图线程几乎一直占着锁，qz_item 常被饿上好几次拷图）；修复后约 10 µs
    CHECK(nMedianUs * 4 < nCopyAvgUs);
}