#include "CameraPluginHost.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

using namespace quartz::vision;

static QString pluginDir() { return QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras"); }

TEST_CASE("相机插件宿主加载假插件") {
    CameraPluginHost host;
    const int nLoaded = host.loadAll(pluginDir());
    CHECK(nLoaded >= 1);
    CHECK(host.brands().contains(QStringLiteral("Fake")));
    const QuartzCameraVTable* pVt = host.vtableOf(QStringLiteral("Fake"));
    REQUIRE(pVt != nullptr);
    CHECK(pVt->nStructSize == sizeof(QuartzCameraVTable));
    CHECK(QString::fromUtf8(pVt->brand()) == QStringLiteral("Fake"));
    bool bFound = false;
    for (const CameraPluginRecord& rec : host.records())
        if (rec.strBrand == QStringLiteral("Fake")) { bFound = true; CHECK(rec.bLoaded); CHECK(rec.strReason.isEmpty()); }
    CHECK(bFound);
}

TEST_CASE("同一目录加载两次不重复注册") {
    CameraPluginHost host;
    const int nFirst  = host.loadAll(pluginDir());
    const int nSecond = host.loadAll(pluginDir());
    CHECK(nFirst >= 1);
    // 20260904 ZJH 第二遍必须一个都不加载：LoadLibrary 会增引用计数，重复注册会让品牌表指向同一张表两次
    CHECK(nSecond == 0);
}

TEST_CASE("目录不存在返回零且不崩") {
    CameraPluginHost host;
    CHECK(host.loadAll(QStringLiteral("Z:/no/such/dir")) == 0);
    CHECK(host.records().isEmpty());
    CHECK(host.vtableOf(QStringLiteral("Fake")) == nullptr);
}

TEST_CASE("非插件 DLL 被拒绝且给出原因") {
    // 20260904 ZJH 把一个不导出 quartzCameraAbiVersion 的 DLL（拿 quartz_abi.dll 顶替）放进临时目录，
    // 宿主应当记一条 bLoaded=false 且 strReason 非空，而不是崩或静默跳过
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strSrc = QCoreApplication::applicationDirPath() + QStringLiteral("/quartz_abi.dll");
    if (!QFile::exists(strSrc)) return;                       // 该产物不在同目录时跳过本例
    const QString strDst = tmp.path() + QStringLiteral("/quartz_cam_bogus.dll");
    REQUIRE(QFile::copy(strSrc, strDst));
    CameraPluginHost host;
    CHECK(host.loadAll(tmp.path()) == 0);
    REQUIRE(host.records().size() == 1);
    CHECK_FALSE(host.records().front().bLoaded);
    CHECK_FALSE(host.records().front().strReason.isEmpty());
}
