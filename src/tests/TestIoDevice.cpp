// 20260929 ZJH M9 C6a（设计 §1「C6 细化」，先红后绿）：IO / 光源设备插件——宿主加载假插件、包装类读写输出、输出回环出输入沿、脉冲、光源、越界与关后行为
#include "Clock.h"
#include "IoDevice.h"
#include "IoPluginHost.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>   // 20261102 ZJH P4-7：核插件文件落在哪个目录
#include <QElapsedTimer>
#include <QMutex>
#include <QThread>
#include <vector>

using namespace quartz::vision;

namespace {
// 20260929 ZJH 全文件共用一个宿主：同一目录只加载一次（宿主约束）
IoPluginHost& ioHost() {
    static IoPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/io"));            // 20261102 ZJH 程序目录：演示用的假 IO（合格的那个先登记）
        s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/testroot/plugins/io"));   // 20261102 ZJH P4-7：只给用例用的核验变体（不进程序目录）
        s_bLoaded = true;
    }
    return s_host;
}
const QuartzIoVTable* fakeIo() { return ioHost().vtableOf(QStringLiteral("Fake")); }

// 20260929 ZJH 收到的沿：线号、上升与否、主机时刻、回调所在线程
struct Edge { int nLine = -1; bool bRising = false; qint64 nTsUs = 0; Qt::HANDLE hThread = nullptr; };
struct Edges {
    QMutex            mutex;
    std::vector<Edge> vec;
    size_t count() { QMutexLocker l(&mutex); return vec.size(); }
    Edge   at(size_t i) { QMutexLocker l(&mutex); return i < vec.size() ? vec[i] : Edge{}; }
};
IoDevice::EdgeHandler collect(Edges& e) {
    return [&e](int nLine, bool bRising, qint64 nTsUs) {
        QMutexLocker l(&e.mutex);
        e.vec.push_back({nLine, bRising, nTsUs, QThread::currentThreadId()});
    };
}
bool waitEdges(Edges& e, size_t nWant, int nMs) {
    QElapsedTimer t; t.start();
    while (t.elapsed() < nMs) { if (e.count() >= nWant) return true; QThread::msleep(5); }
    return e.count() >= nWant;
}
}

TEST_CASE("M9 C6a IO 插件宿主：加载假 IO 插件、按品牌登记、版本 1.0；函数表大小判据；目录不存在返回 0 不崩") {
    REQUIRE(ioHost().brands().contains(QStringLiteral("Fake")));
    const QuartzIoVTable* pVt = fakeIo();
    REQUIRE(pVt != nullptr);
    CHECK(pVt->nStructSize == sizeof(QuartzIoVTable));
    CHECK(IoPluginHost::vtableSizeOk(static_cast<unsigned int>(QUARTZ_IO_VTABLE_SIZE_V10)));
    CHECK_FALSE(IoPluginHost::vtableSizeOk(static_cast<unsigned int>(QUARTZ_IO_VTABLE_SIZE_V10) - 1));
    CHECK_FALSE(IoPluginHost::vtableSizeOk(static_cast<unsigned int>(sizeof(QuartzIoVTable)) + 8));
    bool bFound = false;
    for (const IoPluginRecord& r : ioHost().records()) {
        if (!r.bLoaded || r.strBrand != QStringLiteral("Fake")) continue;
        bFound = true;
        CHECK(r.strVersion == QStringLiteral("1.0"));
        CHECK(r.strReason.isEmpty());
    }
    CHECK(bFound);
    CHECK(ioHost().vtableOf(QStringLiteral("NoSuchBrand")) == nullptr);
    IoPluginHost other;
    CHECK(other.loadAll(QDir::tempPath() + QStringLiteral("/quartz_no_such_io_dir_c6a")) == 0);
    CHECK(other.brands().isEmpty());
}

TEST_CASE("M9 C6a 假 IO：列出设备 sim；打开后 8 入 8 出 4 路光源；不存在的设备打不开并说明、不留半开；空函数表不崩") {
    IoDevice dev(fakeIo(), QStringLiteral("IO1"));
    CHECK(dev.name() == QStringLiteral("IO1"));
    CHECK(dev.brand() == QStringLiteral("Fake"));
    CHECK(dev.enumerate() == QStringList{QStringLiteral("sim")});
    QString strErr;
    CHECK_FALSE(dev.open(QStringLiteral("nosuch"), &strErr));
    CHECK(strErr.contains(QStringLiteral("nosuch")));
    CHECK_FALSE(dev.isOpen());
    CHECK_FALSE(dev.isConnected());
    REQUIRE_MESSAGE(dev.open(QStringLiteral("sim"), &strErr), strErr.toStdString());
    CHECK(dev.isOpen());
    CHECK(dev.isConnected());
    CHECK(dev.inputCount() == 8);
    CHECK(dev.outputCount() == 8);
    CHECK(dev.lightCount() == 4);
    dev.close();
    CHECK_FALSE(dev.isOpen());
    CHECK_FALSE(dev.isConnected());
    IoDevice none(nullptr, QStringLiteral("IO0"));
    strErr.clear();
    CHECK_FALSE(none.open(QStringLiteral("sim"), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(none.inputCount() == 0);
}

TEST_CASE("M9 C6a 输出回环到同号输入：读回一致；沿在插件线程上回调、上升与下降各一次、带主机时刻；同电平重写不出沿") {
    IoDevice dev(fakeIo(), QStringLiteral("IO1"));
    QString strErr;
    REQUIRE_MESSAGE(dev.open(QStringLiteral("sim"), &strErr), strErr.toStdString());
    Edges e;
    dev.setEdgeHandler(collect(e));
    const qint64 nT0 = quartz::foundation::nowUs();
    REQUIRE(dev.writeOutput(2, true, &strErr));
    bool bOn = false;
    REQUIRE(dev.readOutput(2, &bOn, &strErr));
    CHECK(bOn);
    REQUIRE(dev.readInput(2, &bOn, &strErr));
    CHECK(bOn);
    REQUIRE(waitEdges(e, 1, 2000));
    REQUIRE(dev.writeOutput(2, true, &strErr));    // 同电平：不出沿
    REQUIRE(dev.writeOutput(2, false, &strErr));
    REQUIRE(waitEdges(e, 2, 2000));
    QThread::msleep(100);
    CHECK(e.count() == 2);
    CHECK(e.at(0).nLine == 2);
    CHECK(e.at(0).bRising);
    CHECK(e.at(0).nTsUs >= nT0);
    CHECK(e.at(0).hThread != QThread::currentThreadId());   // 插件线程上回调，不在调用方线程
    CHECK(e.at(1).nLine == 2);
    CHECK_FALSE(e.at(1).bRising);
    CHECK(e.at(1).nTsUs >= e.at(0).nTsUs);
    CHECK(dev.edgeCount() == 2u);
    REQUIRE(dev.readInput(3, &bOn, &strErr));
    CHECK_FALSE(bOn);                              // 没动过的那一路
    dev.close();
}

TEST_CASE("M9 C6a 脉冲：先上升后下降、间隔约为脉宽、不阻塞调用方；脉宽不对拒绝") {
    IoDevice dev(fakeIo(), QStringLiteral("IO1"));
    QString strErr;
    REQUIRE_MESSAGE(dev.open(QStringLiteral("sim"), &strErr), strErr.toStdString());
    Edges e;
    dev.setEdgeHandler(collect(e));
    QElapsedTimer t;
    t.start();
    REQUIRE(dev.pulseOutput(5, 80, &strErr));
    CHECK(t.elapsed() < 50);                       // 不等脉宽走完
    REQUIRE(waitEdges(e, 2, 2000));
    CHECK(e.at(0).nLine == 5);
    CHECK(e.at(0).bRising);
    CHECK(e.at(1).nLine == 5);
    CHECK_FALSE(e.at(1).bRising);
    const qint64 nWidthUs = e.at(1).nTsUs - e.at(0).nTsUs;
    CHECK(nWidthUs >= 60000);                      // 80 ms 脉宽，留 20 ms 调度余量
    CHECK(nWidthUs <= 1000000);
    bool bOn = true;
    REQUIRE(dev.readOutput(5, &bOn, &strErr));
    CHECK_FALSE(bOn);
    strErr.clear();
    CHECK_FALSE(dev.pulseOutput(5, 0, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    dev.close();
}

TEST_CASE("M9 C6a 光源：亮度 0–1000 读回、越界拒绝且不改原值；通道越界拒绝；频闪通道与脉宽越界拒绝") {
    IoDevice dev(fakeIo(), QStringLiteral("L1"));
    QString strErr;
    REQUIRE_MESSAGE(dev.open(QStringLiteral("sim"), &strErr), strErr.toStdString());
    REQUIRE(dev.setLight(1, 750, &strErr));
    int nLevel = 0;
    REQUIRE(dev.getLight(1, &nLevel, &strErr));
    CHECK(nLevel == 750);
    CHECK_FALSE(dev.setLight(1, QUARTZ_IO_LIGHT_MAX + 1, &strErr));
    CHECK_FALSE(dev.setLight(1, -1, &strErr));
    REQUIRE(dev.getLight(1, &nLevel, &strErr));
    CHECK(nLevel == 750);                          // 拒了不改
    strErr.clear();
    CHECK_FALSE(dev.setLight(4, 100, &strErr));    // 通道 0..3
    CHECK(strErr.contains(QStringLiteral("4")));
    REQUIRE(dev.strobe(0, 500, &strErr));
    CHECK_FALSE(dev.strobe(9, 500, &strErr));
    CHECK_FALSE(dev.strobe(0, 0, &strErr));
    dev.close();
}

TEST_CASE("M9 C6a 线号越界读写都拒绝并说明、不崩；没打开时操作都失败") {
    IoDevice dev(fakeIo(), QStringLiteral("IO1"));
    QString strErr;
    CHECK_FALSE(dev.writeOutput(0, true, &strErr));   // 没打开
    CHECK_FALSE(strErr.isEmpty());
    REQUIRE_MESSAGE(dev.open(QStringLiteral("sim"), &strErr), strErr.toStdString());
    strErr.clear();
    CHECK_FALSE(dev.writeOutput(8, true, &strErr));
    CHECK(strErr.contains(QStringLiteral("8")));
    CHECK_FALSE(dev.writeOutput(-1, true, &strErr));
    bool bOn = false;
    CHECK_FALSE(dev.readInput(99, &bOn, &strErr));
    CHECK_FALSE(dev.readOutput(8, &bOn, &strErr));
    dev.close();
}

TEST_CASE("M9 C6a 关闭：挂着的脉冲作废、关后不再有沿回调；可再开、状态从零开始、处理器照旧") {
    IoDevice dev(fakeIo(), QStringLiteral("IO1"));
    QString strErr;
    REQUIRE_MESSAGE(dev.open(QStringLiteral("sim"), &strErr), strErr.toStdString());
    Edges e;
    dev.setEdgeHandler(collect(e));
    REQUIRE(dev.pulseOutput(6, 300, &strErr));
    REQUIRE(waitEdges(e, 1, 2000));                // 上升沿到了
    dev.close();                                   // 300 ms 的复位还没到点
    const size_t nAtClose = e.count();
    QThread::msleep(500);
    CHECK(e.count() == nAtClose);                  // 关了之后一个沿都不许再来
    REQUIRE_MESSAGE(dev.open(QStringLiteral("sim"), &strErr), strErr.toStdString());
    bool bOn = true;
    REQUIRE(dev.readOutput(6, &bOn, &strErr));
    CHECK_FALSE(bOn);                              // 新接上：从零开始
    REQUIRE(dev.writeOutput(1, true, &strErr));
    CHECK(waitEdges(e, nAtClose + 1, 2000));       // 处理器跨开关照旧有效
    dev.close();
}

TEST_CASE("M9 C6a IO 插件宿主核验：主版本不同拒、次版本比宿主高拒、同品牌第二个拒并点名谁先登记；合格的只登记一个品牌") {
    auto recOf = [](const QString& strFileEnd) {
        for (const IoPluginRecord& r : ioHost().records()) if (r.strFile.endsWith(strFileEnd)) return r;
        return IoPluginRecord{};
    };
    const IoPluginRecord rMajor = recOf(QStringLiteral("quartz_io_fake_major2.dll"));
    REQUIRE_FALSE(rMajor.strFile.isEmpty());
    CHECK_FALSE(rMajor.bLoaded);
    CHECK(rMajor.strVersion == QStringLiteral("2.0"));
    CHECK(rMajor.strReason.contains(QStringLiteral("主版本")));
    const IoPluginRecord rMinor = recOf(QStringLiteral("quartz_io_fake_minor9.dll"));
    REQUIRE_FALSE(rMinor.strFile.isEmpty());
    CHECK_FALSE(rMinor.bLoaded);
    CHECK(rMinor.strReason.contains(QStringLiteral("次版本")));
    const IoPluginRecord rDup = recOf(QStringLiteral("quartz_io_fake_dup.dll"));
    REQUIRE_FALSE(rDup.strFile.isEmpty());
    CHECK_FALSE(rDup.bLoaded);
    CHECK(rDup.strReason.contains(QStringLiteral("quartz_io_fake.dll")));   // 点名先登记的那个文件
    // 20260930 ZJH P6i：合格的那一个登记了（三个变体没登记由上面三组查）。不要求 plugins/io 里只有假插件：
    // scripts/new_camera.ps1 生成的新品牌 IO 插件也落在这里，原来的「品牌表恰好是 {Fake}」会让加新插件的人全量先红一条
    const IoPluginRecord rGood = recOf(QStringLiteral("quartz_io_fake.dll"));
    REQUIRE_FALSE(rGood.strFile.isEmpty());
    CHECK(rGood.bLoaded);
    CHECK(ioHost().brands().contains(QStringLiteral("Fake")));
}

// 20261102 ZJH P4-7（用户 11-01 现场走查第 15 条「测试用假插件进了程序目录」）：只给用例用的核验变体落 testroot/plugins/io，
// 程序目录 plugins/io 只留演示与缺省方案要用的假 IO（quartz.exe 启动时逐个加载、刷一屏 WARN 的就是这几个）
TEST_CASE("P4-7 test-only IO plugin variants live under testroot, not in the program's plugins/io; the demo fake stays") {
    const QString strApp = QCoreApplication::applicationDirPath();   // 20261102 ZJH exe 目录
    for (const char* szName : {"quartz_io_fake_major2.dll", "quartz_io_fake_minor9.dll", "quartz_io_fake_dup.dll"}) {   // 20261102 ZJH 三个核验变体
        INFO(std::string(szName));   // 20261102 ZJH 失败时点名哪个文件（const char* 会打成地址）
        CHECK_FALSE(QFileInfo::exists(strApp + QStringLiteral("/plugins/io/") + QString::fromLatin1(szName)));   // 20261102 ZJH 程序目录里没有
        CHECK(QFileInfo::exists(strApp + QStringLiteral("/testroot/plugins/io/") + QString::fromLatin1(szName)));   // 20261102 ZJH 在用例目录
    }
    CHECK(QFileInfo::exists(strApp + QStringLiteral("/plugins/io/quartz_io_fake.dll")));   // 20261102 ZJH 演示用的照旧在程序目录
}
