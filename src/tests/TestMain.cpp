#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>
#include "CrashGuard.h"
#include "Foundation.h"
#include "ProcessQos.h"   // 20261014 ZJH Q12a 评审 A-m2：测试进程退出节能调度
#include "WorkerHost.h"
#include <QCoreApplication>
#include <QString>
#include <QThread>
#include <cstring>
#include <exception>
#include <memory>
#include <stdexcept>

namespace {
// 20260902 ZJH 只在子进程里用：onStarted 一进工作线程就抛，模拟产线上最常见的崩法——
// 工位线程里逃逸的 HALCON/std 异常。不需要 Q_OBJECT：它没有自己的信号槽，只重写了基类的虚槽
class ThrowingWorker : public quartz::foundation::WorkerBase {
public:
    explicit ThrowingWorker(const QString& strName) : WorkerBase(strName) {}
    void onStarted() override { throw std::runtime_error("thread-throw"); }
};
}

// 20260902 ZJH 崩溃守卫的集成测试：父进程用 --crash-child <目录> <av|terminate|thread-throw> 起一个自己，
// 让它真的崩，再检查目录里有没有 dmp 与遗言。要在 doctest 之前拦下，且不进 doctest
static int runCrashChild(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    quartz::foundation::CrashGuardConfig cfg;
    cfg.strCrashDir = QString::fromLocal8Bit(argv[2]);
    cfg.contextProvider = [] { return QStringLiteral("recipe=demo v1"); };
    if (!quartz::foundation::CrashGuard::install(cfg)) return 98;
    if (std::strcmp(argv[3], "av") == 0) {
        volatile int* pNull = nullptr;
        *pNull = 1;                        // 20260902 ZJH 访问违例
    } else if (std::strcmp(argv[3], "thread-throw") == 0) {
        // 20260902 ZJH 工作线程逃逸异常：异常穿过 Qt 那个 noexcept 的线程入口触发 std::terminate，
        // 由工作线程自己装的处理器写 dump 与遗言（终审 C1）。进程应当死在处理器里，退出码与 terminate 模式相同
        quartz::foundation::WorkerHost host(std::make_unique<ThrowingWorker>(QStringLiteral("thrower")));
        if (!host.start()) return 98;
        for (int i = 0; i < 100; ++i) QThread::msleep(50);   // 20260902 ZJH 最多等 5 秒；没死成就落到下面的 99
    } else {
        std::terminate();
    }
    return 99;   // 20260902 ZJH 不该到这里
}

// 20261102 ZJH 决定 U2 删 BV：原来的对位界面冒烟子进程入口（--align-ui-child，TestAlignUi.cpp）随对位页删除
// 20261010 ZJH Q1-13：装配界面冒烟子进程入口（TestAsmUi.cpp）。--asm-ui-child <场景> <根目录>：阶段板、工步追踪、主干锁定
int runAsmUiChild(int argc, char** argv);
// 20261011 ZJH Q2b：检测工位 MERLIC 两栏编辑的界面子进程入口（TestToolFlowUi.cpp）。--toolflow-ui-child <场景> <根目录>：编辑器写入口、工具流程、工作区、版面
int runToolFlowUiChild(int argc, char** argv);
// 20261019 ZJH Q14a：操作员界面设计器的界面子进程入口（TestUiDesignerUi.cpp）。--uidesign-ui-child <场景> <根目录>：生产态自由摆放、设计页
int runUiDesignUiChild(int argc, char** argv);
// 20261111 ZJH S1：计算工具规则表搬进主界面工作区的界面子进程入口（TestCalcRulesPanelUi.cpp）。--calcrules-ui-child <场景> <根目录>
int runCalcRulesUiChild(int argc, char** argv);
// 20261111 ZJH S2：分穴搬进主界面模板页的界面子进程入口（TestCavityTemplateUi.cpp）。--cavity-ui-child <场景> <根目录>
int runCavityUiChild(int argc, char** argv);
// 20261111 ZJH S3：模板页补齐（存 / 装模板包、标准形状、体检、金字塔层、多模板改名与启停、自动建议、五步对照）的界面子进程入口（TestTemplateExtrasUi.cpp）。--tplextras-ui-child <场景> <根目录>
int runTplExtrasUiChild(int argc, char** argv);
// 20261111 ZJH S4b：逐个检测「看第几个」搬进主界面调机图条的界面子进程入口（TestInstanceViewUi.cpp）。--instview-ui-child <场景> <根目录>
int runInstViewUiChild(int argc, char** argv);

// 20260902 ZJH 先起一个不跑事件循环的 QCoreApplication：Paths 要用 applicationDirPath()，
// WorkerHost 测试要用信号槽队列投递
int main(int argc, char** argv) {
    // 20261014 ZJH Q12a 评审 A-m2：测试进程也退出 Windows 节能调度（同 quartz.exe）——用例里有计时门槛，进程被系统放进节能调度（降频、偏小核）
    // 时会无故变红；结论不记日志（这里还没有日志），用例 TestProcessQos 自己会改这个设定、收尾还原成这里设的值。
    // 20261026 ZJH 挪到子进程分流之前：界面子进程（--*-ui-child）没有窗口、在后台跑，原来分流在前、它们一直留在系统管的节能调度里
    //（10-26 实测强制节能调度 + 小核争用时 inspector 场景从 14 s 拖到 47 s，场景里 3 s 的等待门槛随时会被吃掉）
    quartz::foundation::applyStartupPowerThrottling();
    if (argc >= 4 && std::strcmp(argv[1], "--crash-child") == 0) return runCrashChild(argc, argv);
    if (argc >= 4 && std::strcmp(argv[1], "--asm-ui-child") == 0) return runAsmUiChild(argc, argv);       // 20261010 ZJH Q1-13 装配界面冒烟子进程
    if (argc >= 4 && std::strcmp(argv[1], "--toolflow-ui-child") == 0) return runToolFlowUiChild(argc, argv);   // 20261011 ZJH Q2b 检测工位两栏编辑子进程
    if (argc >= 4 && std::strcmp(argv[1], "--uidesign-ui-child") == 0) return runUiDesignUiChild(argc, argv);   // 20261019 ZJH Q14a 设计器界面子进程
    if (argc >= 4 && std::strcmp(argv[1], "--calcrules-ui-child") == 0) return runCalcRulesUiChild(argc, argv);   // 20261111 ZJH S1 计算规则表界面子进程
    if (argc >= 4 && std::strcmp(argv[1], "--cavity-ui-child") == 0) return runCavityUiChild(argc, argv);   // 20261111 ZJH S2 模板页穴位界面子进程
    if (argc >= 4 && std::strcmp(argv[1], "--tplextras-ui-child") == 0) return runTplExtrasUiChild(argc, argv);   // 20261111 ZJH S3 模板页补齐界面子进程
    if (argc >= 4 && std::strcmp(argv[1], "--instview-ui-child") == 0) return runInstViewUiChild(argc, argv);   // 20261111 ZJH S4b 逐个检测「看第几个」界面子进程
    QCoreApplication app(argc, argv);
    doctest::Context context(argc, argv);
    const int nFailed = context.run();
    // 20260902 ZJH 单例故意泄漏后没有静态析构给它们收尾了，进程返回前显式停机：看门狗先停、日志垫底（终审 I4）
    quartz::foundation::shutdownFoundation();
    return nFailed;
}
