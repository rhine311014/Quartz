#include "CameraPluginHost.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QThread>
#include <string>
#include <windows.h>   // 20261005 ZJH GetModuleHandleW / FreeLibrary：卸载临时目录里的测试插件副本

using namespace quartz::vision;

static QString pluginDir() { return QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras"); }

namespace {

// 20261005 ZJH 装测试插件副本的临时目录。病根：CameraPluginHost 按设计绝不 FreeLibrary（类注释②，海康陷阱 #1），
// 而 Windows 不许删除仍映射着的映像文件，QTemporaryDir 析构时 removeRecursively 删不掉 DLL 又不报错——
// 每次全量都在 %TEMP% 留两个 quartz_tests-* 目录（10-05 实测已累积约 2500 个）。本类析构时先卸掉
// 「从本目录映射进来」的模块，再删目录。
// 安全边界：只按本目录下的全路径找模块，pluginDir() 下的原件、海康插件、MVS 运行时都不可能命中；
// 放进来的只能是只链标准库、加载时不起线程的假插件（假相机 / 假 IO），卸载无副作用。
// 用法：必须声明在 CameraPluginHost 之前——局部对象逆序析构，宿主先死，本类后卸载、后删除
class ScopedPluginDir {
public:
    ScopedPluginDir() = default;
    ~ScopedPluginDir() { release(); }   // 20261005 ZJH REQUIRE 失败提前出作用域也会走到这里，照样清理
    ScopedPluginDir(const ScopedPluginDir&) = delete;
    ScopedPluginDir& operator=(const ScopedPluginDir&) = delete;

    bool    isValid() const { return m_tmp.isValid(); }   // 20261005 ZJH 临时目录是否建成
    QString path() const { return m_tmp.path(); }         // 20261005 ZJH 目录路径；删掉后给回空串

private:
    void release() {
        // 20261005 ZJH 目录没建成就没有可卸、可删的东西
        if (!m_tmp.isValid()) return;
        const QDir dir(m_tmp.path());
        const QStringList lstDll = dir.entryList({QStringLiteral("*.dll")}, QDir::Files);   // 20261005 ZJH 用例拷进来的插件副本
        // 20261005 ZJH 逐个卸载：本进程从这个路径映射进来的模块才会被找到
        for (const QString& strName : lstDll) {
            // 20261005 ZJH GetModuleHandleW 要求反斜杠全路径（宿主用正斜杠 LoadLibraryW，加载器会规范化成反斜杠再记）
            const std::wstring wstrPath = QDir::toNativeSeparators(dir.absoluteFilePath(strName)).toStdWString();
            // 20261005 ZJH 宿主对同一文件只 LoadLibrary 一次（类注释③），引用计数通常为 1；循环到找不到为止，上限 8 次防死循环
            for (int nTry = 0; nTry < 8; ++nTry) {
                HMODULE hModule = GetModuleHandleW(wstrPath.c_str());   // 20261005 ZJH 不增加引用计数，只查
                if (!hModule) break;                                     // 20261005 ZJH 已卸干净（或根本没被加载）
                FreeLibrary(hModule);                                    // 20261005 ZJH 抵掉宿主那次 LoadLibrary
            }
        }
        // 20261005 ZJH 删目录：杀毒软件可能刚扫完新 DLL、短暂占着文件，最多重试约 1 秒；
        // 仍删不掉就留给用例末尾的 CHECK_FALSE(exists) 报红，不在这里吞掉
        for (int nTry = 0; nTry < 20; ++nTry) {
            if (m_tmp.remove()) return;   // 20261005 ZJH 删除成功（remove 失败不会作废句柄，可以重试）
            QThread::msleep(50);
        }
    }

    QTemporaryDir m_tmp;   // 20261005 ZJH 模板仍是 quartz_tests-XXXXXX，自动删除作为最后一道兜底保留
};

}  // namespace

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
    // 20260904 ZJH 把一个不导出 quartzCameraAbiVersion 的 DLL 放进临时目录，
    // 宿主应当记一条 bLoaded=false 且 strReason 非空，而不是崩或静默跳过
    // 20261005 ZJH 顶替品由 quartz_abi.dll 改为假 IO 插件：用例末尾要卸载副本才删得掉目录，quartz_abi 链着 Qt，
    // 卸它的第二份副本会跑一遍那份副本的静态析构；假 IO 插件只链标准库、加载时不起线程，卸载无副作用，
    // 而且它只导出 quartzIo* 两个符号——「放错目录的别类设备插件」正是这条用例要拒的那种 DLL
    const QString strSrc = QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/io/quartz_io_fake.dll");
    if (!QFile::exists(strSrc)) return;                       // 该产物不在预期目录时跳过本例
    QString strRoot;   // 20261005 ZJH 记下临时目录路径：出下面的作用域后核它确实被删掉
    {
        ScopedPluginDir tmp;   // 20261005 ZJH 必须先于 host 声明：host 先析构，tmp 再卸载副本、删目录
        REQUIRE(tmp.isValid());
        strRoot = tmp.path();   // 20261005 ZJH 必须在作用域内取：目录删掉后 path() 给回空串
        const QString strDst = tmp.path() + QStringLiteral("/quartz_cam_bogus.dll");
        REQUIRE(QFile::copy(strSrc, strDst));
        CameraPluginHost host;
        CHECK(host.loadAll(tmp.path()) == 0);
        REQUIRE(host.records().size() == 1);
        CHECK_FALSE(host.records().front().bLoaded);
        CHECK_FALSE(host.records().front().strReason.isEmpty());
        // 20261005 ZJH 原因要点名缺的相机导出符号，证明是「不是相机插件」被拒，而不是 LoadLibrary 本身失败
        CHECK(host.records().front().strReason.contains(QStringLiteral("quartzCameraAbiVersion")));
    }
    // 20261005 ZJH 临时目录必须随用例结束删干净：此前宿主不卸载 DLL、映像文件删不掉，每次全量都在 %TEMP% 留一个
    CHECK_FALSE(QFileInfo::exists(strRoot));
}

// 20260905 ZJH 终审修复波（I5/⑦）：清单缺失时的行为定案——宿主保持品牌无关，不为任何品牌内置回退目录，
// 清单缺失/损坏统一按「不置目录，按系统默认搜索顺序 LoadLibrary」处理（CameraPluginHost.cpp::
// firstExistingRuntimeDir 的既有行为，本轮只是把它写进设计文档 §11 并补这条验证）。假插件没有厂商运行时
// 依赖（只链标准 CRT/STL，CameraAbi.h 顶部注释：相机插件绝不链 quartz_abi/Qt/HALCON），天然是验证这条行为
// 的最佳对象：只拷 DLL 本体到一个全新的临时目录，刻意不拷同名 .json 清单，加载仍应成功
TEST_CASE("清单缺失时按系统默认搜索顺序加载，不影响加载成功") {
    const QString strSrc = pluginDir() + QStringLiteral("/quartz_cam_fake.dll");
    if (!QFile::exists(strSrc)) return;   // 该产物不在预期目录时跳过本例，同文件其它用例同款写法
    QString strRoot;   // 20261005 ZJH 记下临时目录路径：出下面的作用域后核它确实被删掉
    {
        ScopedPluginDir tmp;   // 20261005 ZJH 必须先于 host 声明：host 先析构，tmp 再卸载副本、删目录
        REQUIRE(tmp.isValid());
        strRoot = tmp.path();   // 20261005 ZJH 必须在作用域内取：目录删掉后 path() 给回空串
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
    // 20261005 ZJH 临时目录必须随用例结束删干净：此前宿主不卸载 DLL、映像文件删不掉，每次全量都在 %TEMP% 留一个
    CHECK_FALSE(QFileInfo::exists(strRoot));
}
