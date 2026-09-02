#include <doctest/doctest.h>
#include "Clock.h"
#include "Paths.h"
#include <QDir>
#include <QThread>
#include <QUuid>

using namespace quartz::foundation;

TEST_CASE("Clock: 单调不倒退，sleep 10ms 至少走 9000us") {
    const qint64 nA = nowUs();
    QThread::msleep(10);
    const qint64 nB = nowUs();
    CHECK(nB >= nA);
    CHECK(nB - nA >= 9000);
}

TEST_CASE("Paths: 子目录从根派生，ensureDir 真的建目录") {
    // 20260902 ZJH 用随机子目录，测试之间互不干扰，跑完删掉
    const QString strRoot = QDir::tempPath() + "/quartz_test_" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    Paths::setRoot(strRoot);
    CHECK(Paths::root() == strRoot);
    CHECK(Paths::logs() == strRoot + "/logs");
    CHECK(Paths::config() == strRoot + "/config");
    CHECK(Paths::recipes() == strRoot + "/recipes");
    CHECK(Paths::pluginsTools() == strRoot + "/plugins/tools");
    CHECK(Paths::pluginsCameras() == strRoot + "/plugins/cameras");

    QString strErr;
    CHECK(Paths::ensureDir(Paths::pluginsTools(), &strErr));
    CHECK(strErr.isEmpty());
    CHECK(QDir(Paths::pluginsTools()).exists());
    QDir(strRoot).removeRecursively();

    // 20260902 ZJH F5：复位到默认根，别让 s_strRoot 停留在已删除的临时目录上影响后续测试
    Paths::setRoot(QString());
    CHECK(Paths::root() != strRoot);
    CHECK_FALSE(Paths::root().isEmpty());
}
