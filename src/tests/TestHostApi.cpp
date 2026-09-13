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
#include <QString>
#include <QUuid>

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

// 20260913 ZJH root 直接指向测试程序自己的目录：plugins/tools 与 plugins/cameras 都已经
// 由构建过程摆在那儿了，不用再造一套或做软链
QString testRoot() { return QCoreApplication::applicationDirPath(); }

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
