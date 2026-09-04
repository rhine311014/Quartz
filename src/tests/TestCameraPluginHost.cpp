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

// 20260905 ZJH 终审修复波（I5/⑦）：清单缺失时的行为定案——宿主保持品牌无关，不为任何品牌内置回退目录，
// 清单缺失/损坏统一按「不置目录，按系统默认搜索顺序 LoadLibrary」处理（CameraPluginHost.cpp::
// firstExistingRuntimeDir 的既有行为，本轮只是把它写进设计文档 §11 并补这条验证）。假插件没有厂商运行时
// 依赖（只链标准 CRT/STL，CameraAbi.h 顶部注释：相机插件绝不链 quartz_abi/Qt/HALCON），天然是验证这条行为
// 的最佳对象：只拷 DLL 本体到一个全新的临时目录，刻意不拷同名 .json 清单，加载仍应成功
TEST_CASE("清单缺失时按系统默认搜索顺序加载，不影响加载成功") {
    const QString strSrc = pluginDir() + QStringLiteral("/quartz_cam_fake.dll");
    if (!QFile::exists(strSrc)) return;   // 该产物不在预期目录时跳过本例，同文件其它用例同款写法
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strDst = tmp.path() + QStringLiteral("/quartz_cam_fake.dll");
    REQUIRE(QFile::copy(strSrc, strDst));
    // 20260905 ZJH 刻意不拷 quartz_cam_fake.json：firstExistingRuntimeDir() 打开清单文件失败会走"按空
    // runtimeDirs 处理"分支（该函数注释原文），DllDirectoryGuard 因此不置目录，LoadLibrary 走系统默认
    // 搜索顺序——假插件应当照常加载成功，不应因为清单不在而被连累拒绝
    CameraPluginHost host;
    CHECK(host.loadAll(tmp.path()) == 1);
    REQUIRE(host.records().size() == 1);
    CHECK(host.records().front().bLoaded);
    CHECK(host.records().front().strBrand == QStringLiteral("Fake"));
    CHECK(host.records().front().strReason.isEmpty());
    CHECK(host.vtableOf(QStringLiteral("Fake")) != nullptr);
}
