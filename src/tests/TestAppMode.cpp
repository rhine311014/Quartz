// 20260914 ZJH M1-T1：应用态（Run / Setup）与换型忙态。
//
// 为什么这一层值得单测：`AppMode` 是 M1 整个操作骨架的地基——主窗口两态布局、Run 态"一个改参入口
// 都没有"这条硬约束、换型期间的界面灰化，全都从它读。它本身**不含任何部件**（只是个带两个状态的
// QObject），因而在只有 QCoreApplication 的测试进程里就能完整覆盖，不必拖进 QGuiApplication。
//
// 设计文档：docs/superpowers/specs/2026-09-14-quartz-m1-operation-skeleton-design.md §3
#include <doctest/doctest.h>

#include "AppMode.h"
#include "AppSettings.h"

#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>

using namespace quartz::ui;

namespace {

// 20260914 ZJH 与 TestTheme.cpp / TestViewGeometry.cpp 同款：文件级 static。局部 QTemporaryDir 在用例
// 结束时就把目录删了，而 QSettings::setPath 登记的自定义路径是**进程级**、按 (format,scope) 二元组生效、
// 且 Qt 没有"取消登记"的 API——文件级 static 让目录活到进程退出，消掉"全局 path 指向已析构目录"的隐患
static QTemporaryDir s_tmpDir;

// 20260914 ZJH 把 QSettings 与两个作用域一起换到临时目录，析构时原样还原。用 RAII 而不是"用例末尾手动
// 两行"：中间任何一条 REQUIRE 失败都会让 doctest 用异常展开当前用例，手动还原会被跳过，进程级的默认
// 格式从此卡在测试值上、污染后面所有用例（TestViewGeometry.cpp 记过同一个教训）
struct ScopedSettings {
    ScopedSettings() {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, s_tmpDir.path());
        AppSettings::setSettingsScope(QStringLiteral("QuartzTest"), QStringLiteral("AppModeTest"));
    }
    ~ScopedSettings() {
        QSettings::setDefaultFormat(QSettings::NativeFormat);
        AppSettings::setSettingsScope(QStringLiteral("Quartz"), QStringLiteral("Quartz"));
    }
};

}   // namespace

TEST_CASE("AppMode: 两态切换、只在真变化时发信号") {
    REQUIRE(s_tmpDir.isValid());
    ScopedSettings guard;

    AppMode& mode = AppMode::instance();
    mode.setMode(AppMode::Mode::Run);          // 先归位，单例是进程级的，不能假设初值

    QSignalSpy spy(&mode, &AppMode::modeChanged);
    mode.setMode(AppMode::Mode::Setup);
    CHECK(mode.mode() == AppMode::Mode::Setup);
    CHECK(spy.count() == 1);

    // 20260914 ZJH 设成同一个值不发信号。这不是省几次重绘那么简单：主窗口接到 modeChanged 会重排
    // 整个布局（换左右两侧的 QStackedWidget 页），每次重排都会丢掉焦点与滚动位置。一个"设成原值"的
    // 调用若也触发重排，用户正在填的输入框会莫名其妙失焦
    mode.setMode(AppMode::Mode::Setup);
    CHECK(spy.count() == 1);

    mode.setMode(AppMode::Mode::Run);
    CHECK(spy.count() == 2);
    CHECK(mode.mode() == AppMode::Mode::Run);
}

TEST_CASE("AppMode: busy 与 mode 正交——换型不改变你在哪个态") {
    REQUIRE(s_tmpDir.isValid());
    ScopedSettings guard;

    AppMode& mode = AppMode::instance();
    mode.setMode(AppMode::Mode::Setup);
    mode.setBusy(false);

    QSignalSpy spyMode(&mode, &AppMode::modeChanged);
    QSignalSpy spyBusy(&mode, &AppMode::busyChanged);

    // 20260914 ZJH 这是 D1a 那条裁定的核心判据（设计 §1）：总体计划原本要把 Switching 做成第三个
    // 枚举值，那样"换型前是哪个态"这个状态并不会消失、只是被藏到别处，而且每个 switch(mode()) 的
    // 消费者都得多写一支。做成正交的布尔之后，换型全程 mode() 一个字都不变——断言的就是这件事
    mode.setBusy(true, QStringLiteral("换型中：方案 3"));
    CHECK(mode.busy());
    CHECK(mode.mode() == AppMode::Mode::Setup);     // 态没被换型顶掉
    CHECK(spyMode.count() == 0);                    // 也没有人收到一条假的 modeChanged
    REQUIRE(spyBusy.count() == 1);
    CHECK(spyBusy.at(0).at(0).toBool());
    CHECK(spyBusy.at(0).at(1).toString() == QStringLiteral("换型中：方案 3"));

    mode.setBusy(false);
    CHECK_FALSE(mode.busy());
    CHECK(mode.mode() == AppMode::Mode::Setup);     // 换型结束仍回到原来那个态，不必谁去记
    CHECK(spyBusy.count() == 2);

    // 20260914 ZJH 同 mode：重复设同一个 busy 值不发信号（界面灰化是整窗口 setEnabled，重复调会吃焦点）
    mode.setBusy(false);
    CHECK(spyBusy.count() == 2);
}

TEST_CASE("AppMode: 态写进设置、读得回来") {
    REQUIRE(s_tmpDir.isValid());
    ScopedSettings guard;

    AppMode& mode = AppMode::instance();
    mode.setMode(AppMode::Mode::Setup);
    // 20260914 ZJH 直接读设置而不是读单例：要验的是"真的落盘了"，读单例只能读到内存里那份
    CHECK(AppSettings::startupMode() == QStringLiteral("setup"));
    mode.setMode(AppMode::Mode::Run);
    CHECK(AppSettings::startupMode() == QStringLiteral("run"));
}

TEST_CASE("AppMode: autoStart 开着时启动态强制 Run，且不擦掉用户存的值") {
    REQUIRE(s_tmpDir.isValid());
    ScopedSettings guard;

    // 20260914 ZJH 设计 §3.2 的裁定。场景：昨晚有人停在 Setup 态就下班了，今早断电恢复——
    // autoStart 存在的**全部理由**就是"无人值守产线断电重启能自恢复"，若机器带着一整排工程师面板
    // 起来、判定区还是小的，恰好砸在它要守的那个场景上
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 存下 setup
    AppSettings::setAutoStart(true);
    CHECK(AppMode::loadStartupMode() == AppMode::Mode::Run);
    // 20260914 ZJH 压制**不擦值**：用户手动关掉 autoStart 之后，仍该回到他上次停的那个态。
    // 若这里顺手把设置改成 run，那份"我在调机"的意图就被悄悄抹掉了
    CHECK(AppSettings::startupMode() == QStringLiteral("setup"));

    AppSettings::setAutoStart(false);
    CHECK(AppMode::loadStartupMode() == AppMode::Mode::Setup);
}

TEST_CASE("AppMode: 认不出的存值回落 Run，不让一个坏配置把界面卡在半路") {
    REQUIRE(s_tmpDir.isValid());
    ScopedSettings guard;

    AppSettings::setAutoStart(false);   // 先把压制关掉，否则测不到回落
    AppSettings::setStartupMode(QStringLiteral("wizard"));   // 手改配置文件写进一个不存在的态
    // 20260914 ZJH 回落到 Run 而不是 Setup：Run 是"只看不改"的那一态，对一台不知道自己该是什么样的
    // 机器，少给能力比多给安全（同 Theme::applyFromSettings 对坏值回落 Dark 的既有口径）
    CHECK(AppMode::loadStartupMode() == AppMode::Mode::Run);
    AppSettings::setStartupMode(QString());
    CHECK(AppMode::loadStartupMode() == AppMode::Mode::Run);
}

// 20260925 ZJH A2：**身份不够就不能待在调机态**（阿丘对照时挖出、已核代码坐实的缺陷）。
// 缺陷原貌：注销只换一套画面、不离开调机态；启动又按上次的态恢复——会出现「操作员 + 调机态」，
// 编辑器与属性面板都在，改动立刻热更新到产线。规则本身挂在 RunWindow（QWidget，测不到），
// 这里钉住规则的判据与"强制退出不擦偏好"这两件能在测试进程里真跑的事
TEST_CASE("AppMode A2: 没有调机能力就只能在生产态，其余原样放行") {
    CHECK(AppMode::allowedMode(AppMode::Mode::Setup, false) == AppMode::Mode::Run);   // 事故那一格
    CHECK(AppMode::allowedMode(AppMode::Mode::Setup, true) == AppMode::Mode::Setup);
    CHECK(AppMode::allowedMode(AppMode::Mode::Run, false) == AppMode::Mode::Run);
    CHECK(AppMode::allowedMode(AppMode::Mode::Run, true) == AppMode::Mode::Run);      // 有能力也不会被推进调机态
}

TEST_CASE("AppMode A2: 强制退出调机态**不擦**工程师存的「上次停在调机态」") {
    // 20260925 ZJH 与 autoStart「压制但不擦存的值」同一条规矩：一次注销把偏好擦成 run，
    // 工程师下次登录后还得自己再切一次——那是替他改了设置
    ScopedSettings scope;
    AppMode& m = AppMode::instance();
    m.setMode(AppMode::Mode::Run);
    m.setMode(AppMode::Mode::Setup);   // 工程师手动进调机：落盘 setup
    REQUIRE(AppSettings::startupMode() == QStringLiteral("setup"));

    QSignalSpy spy(&m, &AppMode::modeChanged);
    m.forceMode(AppMode::Mode::Run);   // 降权强制退出
    CHECK(m.mode() == AppMode::Mode::Run);
    REQUIRE(spy.count() == 1);         // 界面要靠这个信号把整套布局摆回生产态
    CHECK(AppSettings::startupMode() == QStringLiteral("setup"));   // 存的偏好原样

    m.forceMode(AppMode::Mode::Run);   // 设成原值：不发信号（同 setMode，免得无谓重排布局）
    CHECK(spy.count() == 1);
    m.setMode(AppMode::Mode::Run);     // 收尾：别把单例留在奇怪的态上
}
