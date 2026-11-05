// 20261010 ZJH Q1-12 装配引擎性能闸门（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §1 验收 3、裁定 Q1-k；ADR 0001）。
// 同一组输入（两点、真标定、像素与轴位固定）：
//   ① 基线 = 直接调 FACO 那一串数学函数（computeAssembly，与 AlignEngine FACO 逐位相同，Q1-10 已证）；
//   ② 节点 = 经 FlowEngine 跑装配主干的「计算」动作（动作节点改参 + 恢复、五个条件门、对位计算工步读引擎变量、节点开始钩子、一轮结束成条），不落盘；
//   ③ 端到端（背靠背）= 触发中枢 fire → 工位运行器（节拍帧、线程交接）→ 回复，上一轮一完就触发下一轮；
//   ④ 端到端（空闲后）= 同 ③，但每次先空 6–15 ms 再触发——运行器此时在「没触发」的小睡里，测的是现场 PLC 随机时刻触发时的真实等待。
//   ⑤ 节点数扫描（20261014 ZJH Q12a-T4，设计 docs/superpowers/specs/2026-10-14-quartz-q12a-latency-design.md §6）= N 个「模板」桩连成一条链经 FlowEngine 跑，
//      看每节点的框架开销随 N 怎么涨；原来的「参考：msleep(5) 实际时长」行已删（运行器 Q10a 起空闲时改等上膛，那句小睡生产里不存在了）。
// 各跑 N 次取均值 / P99 / 最小；闸门只看 ② − ①（框架开销）≤ 1000 μs，过了退出码 0，否则 1；③ ④ ⑤ 是参考值，写进报告。
// 只在正式版（Release）下看结论。用法：quartz_asm_bench [次数=1000] [端到端次数=200]
#include "AsmCompute.h"        // computeAssembly：基线直接调的那串数学函数
#include "AsmRuntime.h"        // AsmRuntime / AsmRuntimeDirectory：工步取引擎变量与标定的地方
#include "AsmToolRegistry.h"   // registerAssemblyTools：动作节点与四个工步注册进注册表
#include "AsmTriggerHub.h"     // AsmTriggerHub / AsmRunnerPort：端到端的触发入口
#include "AsmTrunk.h"          // generateTrunk / trunk::kAction：主干流程与动作节点名
#include "Clock.h"             // quartz::foundation::nowUs：端到端计时
#include "FlowEngine.h"        // FlowEngine::instantiate / run / applyParams：节点路径
#include "FrameClock.h"        // FrameClock：装配节拍帧（无像素的触发帧）
#include "PluginHost.h"        // PluginHost：加载条件门插件
#include "ProcessQos.h"        // 20261014 ZJH Q12a 评审 A-m3：退出 Windows 节能调度
#include "StationRunner.h"     // StationRunner：端到端的工位运行器
#include "AlignAngle.h"        // rotateDeg：造场景时旋转点
#include <QCoreApplication>    // 事件循环宿主、applicationDirPath
#include <QElapsedTimer>       // 纳秒级计时（① ②）
#include <QTemporaryDir>       // 运行时的数据目录（不落盘，但构造要一个目录）
#include <QTextStream>         // 标准输出
#include <QThread>             // msleep / yieldCurrentThread
#include <algorithm>           // std::sort / std::max / std::min
#include <atomic>              // std::atomic_bool：停止旗与「回复到了」旗
#include <cmath>               // std::ceil：P99 下标
#include <vector>              // 耗时样本

using namespace quartz::assembly;   // 20261010 ZJH 装配库的类型（AssemblyDef、AsmRuntime …）
using namespace quartz::align;      // 20261010 ZJH 对位数学的类型（Vec2、Axis3、CalibInfo …）

namespace {

// 20261010 ZJH 一组耗时（微秒）的均值、P99 与最小值
struct Stat {
    double dMean = 0.0;   // 均值
    double dP99 = 0.0;    // 第 99 百分位
    double dMin = 0.0;    // 最小
};

// 20261010 ZJH 求一组样本的统计量（按值传入：要排序，不动调用方的数组）
// 返回：样本为空时各项都是 0
Stat statOf(std::vector<double> v) {
    Stat s;                        // 20261010 ZJH 结果
    if (v.empty()) return s;       // 20261010 ZJH 没有样本（例如端到端没起来）：全 0
    double dSum = 0.0;             // 20261010 ZJH 累加和
    for (double d : v) dSum += d;  // 20261010 ZJH 逐个累加
    s.dMean = dSum / static_cast<double>(v.size());   // 20261010 ZJH 均值
    std::sort(v.begin(), v.end());                    // 20261010 ZJH 升序后取百分位
    // 20261010 ZJH P99 = 第 ceil(0.99·n) 个（从 1 数），换成下标再减 1；n 很小时夹在最后一个
    s.dP99 = v[std::min(v.size() - 1, static_cast<std::size_t>(std::ceil(0.99 * static_cast<double>(v.size()))) - 1)];
    s.dMin = v.front();            // 20261010 ZJH 最小
    return s;                      // 20261010 ZJH 交回
}

// 20261010 ZJH 两点场景：目标在 (−30,−20)、(30,−20)，对象放偏 (0.3, −0.2, 0.8°)，两台相机各对着一个目标、0.01 mm/px
struct Scene {
    AxisSign sign{1, -1, -1};                                    // 20261010 ZJH 轴向（与 Q1-10 比对用例同一组，含两个反向轴）
    Vec2 vT[2] = {Vec2{-30.0, -20.0}, Vec2{30.0, -20.0}};        // 20261010 ZJH 两个目标点的平台坐标（mm）
    double dScale = 0.01;                                        // 20261010 ZJH 像素当量 mm/px
    // 20261010 ZJH 轴位 a 时第 i 个对象点的平台坐标：先在零位放偏，再按轴位平移旋转（旋转中心在原点）
    Vec2 objectWorld(int i, const Axis3& a) const {
        const Vec2 o0 = rotateDeg(vT[i], 0.8) + Vec2{0.3, -0.2};                        // 20261010 ZJH 零位时的对象点
        return Vec2{sign.nX * a.dX, sign.nY * a.dY} + rotateDeg(o0, sign.nD * a.dD);    // 20261010 ZJH 轴位作用后的位置
    }
    // 20261010 ZJH 平台坐标 w 在第 i 台相机里的像素（图心 1224,1024 对着目标点）
    Vec2 pixel(int i, const Vec2& w) const { return Vec2{1224.0 + (w.dX - vT[i].dX) / dScale, 1024.0 + (w.dY - vT[i].dY) / dScale}; }
    // 20261010 ZJH 第 i 台相机的真标定：纯缩放单应 + 图心对应目标点
    CalibInfo calib(int i) const {
        CalibInfo c;                                                          // 20261010 ZJH 结果
        c.h.arrH = {dScale, 0.0, 0.0, 0.0, dScale, 0.0, 0.0, 0.0, 1.0};      // 20261010 ZJH 像素 → mm 的单应（只缩放）
        c.vBenchImage = Vec2{1224.0, 1024.0};                                 // 20261010 ZJH 基准像素
        c.vBenchPlatform = vT[i];                                             // 20261010 ZJH 基准像素对应的平台坐标
        c.bValid = true;                                                      // 20261010 ZJH 已标定
        return c;                                                             // 20261010 ZJH 交回
    }
};

}   // namespace

// 20261031 ZJH 装配框架开销基准：量基线、节点、端到端各组耗时，按闸门出结论，返回 0 通过、1 不过、2 环境问题
int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);   // 20261010 ZJH 运行器的工作线程要 Qt 事件循环；applicationDirPath 也要它
    // 20261010 ZJH 次数：命令行第 1 个 = ① ② 各跑几次，第 2 个 = ③ ④ 各跑几次；至少 10 次（P99 才有意义）
    const int nRuns = argc > 1 ? std::max(10, QString::fromLocal8Bit(argv[1]).toInt()) : 1000;
    // 20261031 ZJH 第 2 个参数是 ③ ④ 的次数，缺省 200，至少 10
    const int nE2e = argc > 2 ? std::max(10, QString::fromLocal8Bit(argv[2]).toInt()) : 200;
    QTextStream out(stdout);            // 20261010 ZJH 结果打到标准输出（报告直接贴）
    // 20261014 ZJH Q12a 评审 A-m3：同 quartz.exe 退出 Windows 节能调度——③ ④ 的端到端数不能是降频、偏小核下量的；结论打一行
    bool bQosWarn = false;   // 20261014 ZJH 这句该不该算告警
    // 20261031 ZJH 退出 Windows 节能调度，返回一行结论文字
    const QString strQosLine = quartz::foundation::applyStartupPowerThrottling(&bQosWarn);
    // 20261031 ZJH 打出节能调度结论，需告警时加前缀
    out << (bQosWarn ? QStringLiteral("warning: ") : QString()) << strQosLine << "\n";
    QTemporaryDir tmp;                  // 20261010 ZJH 运行时的数据目录（setPersist(false) 后不写，但构造要一个）
    // 20261010 ZJH 注册表：插件目录里的条件门 + 装配的五个内置工具
    quartz::vision::ToolRegistry registry;   // 20261010 ZJH 工具注册表
    quartz::vision::PluginHost host;         // 20261010 ZJH 插件宿主（加载即常驻，进程退出回收）
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);   // 20261010 ZJH exe 旁的 plugins/tools
    auto pDir = std::make_shared<AsmRuntimeDirectory>();   // 20261010 ZJH 运行时目录（工步按工位名找运行时）
    QString strErr;                                        // 20261010 ZJH 各步失败原因
    // 20261010 ZJH 注册失败或没有条件门插件：主干实例化不了，直接报错退出（退出码 2 = 环境问题，不是闸门不过）
    if (!registerAssemblyTools(registry, pDir, &strErr) || !registry.has(QStringLiteral("Condition"))) {
        // 20261031 ZJH 报出失败原因与条件门插件是否在
        out << "setup failed: " << strErr << " (Condition plugin present: " << registry.has(QStringLiteral("Condition")) << ")\n";
        return 2;   // 20261010 ZJH 环境问题
    }
    // 20261010 ZJH 装配定义：两点、四个位置（每点一个目标位置、一个对象位置），两台相机
    Scene sc;            // 20261010 ZJH 场景
    AssemblyDef def;     // 20261010 ZJH 装配定义
    // 20261010 ZJH 点 1、2 各建目标 / 对象两个位置
    for (int p = 1; p <= 2; ++p) {
        // 20261031 ZJH 每点先建目标位置，再建对象位置
        for (bool bTarget : {true, false}) {
            AsmPosition pos;                                                                           // 20261010 ZJH 一个位置
            pos.strName = (bTarget ? QStringLiteral("T%1") : QStringLiteral("O%1")).arg(p);            // 20261010 ZJH 位置名 T1 / O1 …
            pos.strCamera = QStringLiteral("C%1").arg(p);                                              // 20261010 ZJH 点 p 用相机 Cp
            pos.eRole = bTarget ? AsmRole::Target : AsmRole::Object;                                   // 20261010 ZJH 角色
            pos.nPoint = p;                                                                            // 20261010 ZJH 点号
            pos.strStation = QStringLiteral("S·") + pos.strName;                                       // 20261010 ZJH 位置工位名（本程序不建，计算动作用不到）
            def.vecPositions.push_back(pos);                                                           // 20261010 ZJH 收下
        }
    }
    auto pRt = std::make_shared<AsmRuntime>(QStringLiteral("装配1"), def, tmp.path());   // 20261010 ZJH 运行时
    QStringList lstWarn;          // 20261010 ZJH 打开时的告警（空目录：没有）
    pRt->open(&lstWarn);          // 20261010 ZJH 读引擎变量与标定（空目录：全缺省）
    pRt->setPersist(false);       // 20261010 ZJH 不落盘：只量框架开销，不把磁盘写算进去
    const Axis3 a0{0.1, -0.05, 0.02};   // 20261010 ZJH 拍对象时的轴位
    // 20261010 ZJH 引擎变量：直接写入两点的目标与对象 Mark（像素按真标定反算，与拍照工步写进去的形状一样）
    pRt->vars().update([&](AsmVarsData& d) {
        // 20261010 ZJH 两个点
        for (int i = 0; i < 2; ++i) {
            const Vec2 pt = sc.pixel(i, sc.vT[i]);                       // 20261010 ZJH 目标点的像素
            const Vec2 po = sc.pixel(i, sc.objectWorld(i, a0));          // 20261010 ZJH 对象点在轴位 a0 时的像素
            d.mapTargets.insert(i + 1, AsmMark{true, pt.dX, pt.dY, 0.0, 0.9, Axis3{}, 0, QStringLiteral("T%1").arg(i + 1)});   // 20261010 ZJH 目标 Mark
            d.mapObjects.insert(i + 1, AsmMark{true, po.dX, po.dY, 0.8, 0.9, a0, 0, QStringLiteral("O%1").arg(i + 1)});        // 20261010 ZJH 对象 Mark
        }
    });
    // 20261010 ZJH 标定：同一点的目标与对象共用一台相机，标定相同；20261011 ZJH Q2a-T4 按「相机/用途」存
    for (int i = 0; i < 2; ++i) {
        pRt->calib().setCalibFor(QStringLiteral("C%1").arg(i + 1), AsmRole::Target, sc.calib(i));   // 20261010 ZJH 目标
        pRt->calib().setCalibFor(QStringLiteral("C%1").arg(i + 1), AsmRole::Object, sc.calib(i));   // 20261010 ZJH 对象
    }
    pDir->add(pRt);   // 20261010 ZJH 进目录：工步按工位名「装配1」找到它
    // 20261010 ZJH 基线的输入：与对位计算工步从引擎变量 + 标定拼出来的完全一样
    AsmComputeIn in;              // 20261010 ZJH 计算输入
    in.plat = def.platform;       // 20261010 ZJH 平台参数（轴向、旋转中心）
    in.limit = def.limits;        // 20261010 ZJH 超限
    {
        const AsmVarsData v = pRt->vars().snapshot();   // 20261010 ZJH 引擎变量快照
        // 20261010 ZJH 两点 × 目标 / 对象
        for (int p = 1; p <= 2; ++p) {
            // 20261031 ZJH 每点先拼目标位置，再拼对象位置
            for (bool bTarget : {true, false}) {
                const AsmMark m = (bTarget ? v.mapTargets : v.mapObjects).value(p);   // 20261010 ZJH 这一点的 Mark
                AsmPointIn x;                          // 20261010 ZJH 一个计算点
                x.nPoint = p;                          // 20261010 ZJH 点号
                x.bValid = true;                       // 20261010 ZJH 有效
                x.img.vPos = Vec2{m.dX, m.dY};         // 20261010 ZJH 像素
                x.img.dAngle = m.dAngle;               // 20261010 ZJH 模板角
                x.axis = m.axis;                       // 20261010 ZJH 拍照时的轴位
                x.calib = sc.calib(p - 1);             // 20261010 ZJH 标定
                x.strPosition = m.strPosition;         // 20261010 ZJH 位置名
                (bTarget ? in.vecTargets : in.vecObjects).push_back(x);   // 20261010 ZJH 归到目标或对象
            }
        }
    }
    // 20261010 ZJH ① 基线：直接调数学函数
    AsmComputeOut outBase;   // 20261010 ZJH 输出（每次覆盖）
    QString strWhy;          // 20261010 ZJH 失败原因（这组输入不会失败）
    for (int i = 0; i < 100; ++i) computeAssembly(in, &outBase, &strWhy);   // 20261010 ZJH 预热 100 次（缓存、分支预测）
    std::vector<double> vecBase;                        // 20261010 ZJH 样本（μs）
    vecBase.reserve(static_cast<std::size_t>(nRuns));   // 20261010 ZJH 先占好，计时里不扩容
    QElapsedTimer t;                                    // 20261010 ZJH 计时器
    // 20261010 ZJH 计 nRuns 次
    for (int i = 0; i < nRuns; ++i) {
        t.start();                                                              // 20261010 ZJH 起
        computeAssembly(in, &outBase, &strWhy);                                 // 20261010 ZJH 被测
        vecBase.push_back(static_cast<double>(t.nsecsElapsed()) / 1000.0);     // 20261010 ZJH 纳秒 → 微秒
    }
    // 20261010 ZJH ② 节点：FlowEngine 跑主干「计算」动作（动作节点按临时参数改一次、跑完恢复一次，与运行器的临时参数同法）
    quartz::vision::FlowInstance inst;   // 20261010 ZJH 主干实例
    // 20261010 ZJH 实例化失败（例如工具缺了）：环境问题，退出码 2
    if (!quartz::vision::FlowEngine::instantiate(generateTrunk(def, nullptr), registry, inst, &strErr)) { out << "instantiate failed: " << strErr << "\n"; return 2; }
    quartz::abi::ParamSet psCompute, psIdle;   // 20261010 ZJH 临时参数：上 = 计算 / PLC，恢复 = 无动作 / 未知
    psCompute.set(QStringLiteral("action"), static_cast<int>(AsmAction::Compute));   // 20261010 ZJH 动作 3 = 计算
    psCompute.set(QStringLiteral("source"), static_cast<int>(AsmSource::Plc));       // 20261010 ZJH 来源 PLC
    psIdle.set(QStringLiteral("action"), 0);   // 20261010 ZJH 恢复成无动作
    psIdle.set(QStringLiteral("source"), 0);   // 20261010 ZJH 恢复成未知来源
    std::atomic_bool bStop{false};   // 20261010 ZJH 停止旗（不停）
    quint64 nSeq = 0;                // 20261010 ZJH 轮次号
    // 20261010 ZJH 跑一轮：改参 → 运行 → 成条 → 恢复；返回这一轮是否全 OK
    auto runOnce = [&]() {
        quartz::vision::FlowEngine::applyParams(inst, trunk::kAction, psCompute, nullptr);   // 20261010 ZJH 临时参数上
        quartz::abi::ResultTable table;     // 20261010 ZJH 本轮结果表
        quartz::abi::RunContext rc;         // 20261010 ZJH 运行上下文
        rc.pTable = &table;                 // 20261010 ZJH 结果表
        rc.pStop = &bStop;                  // 20261010 ZJH 停止旗
        rc.strStation = QStringLiteral("装配1");   // 20261010 ZJH 工步按这个名字找运行时
        rc.nRunSeq = ++nSeq;                // 20261010 ZJH 新轮次
        const quint64 nThis = rc.nRunSeq;   // 20261010 ZJH 捕获进回调
        quartz::vision::RunRecord rec;      // 20261010 ZJH 这一轮的记录（运行器在 runOne 里填的那几项）
        // 20261010 ZJH 运行：节点开始回调记追踪（与运行器挂的节点开始钩子同一个函数）
        rec.report = quartz::vision::FlowEngine::run(inst, rc, QString(), QString(), [&pRt, nThis](const QString& strNode) { pRt->noteNodeStart(nThis, strNode); });
        rec.nRunSeq = nThis;                // 20261010 ZJH 轮次
        rec.bHasFrame = true;               // 20261010 ZJH 有帧（节拍帧）
        rec.bOk = rec.report.bOk;           // 20261010 ZJH 判定
        pRt->finishRun(rec);                                                                 // 20261010 ZJH 追踪成条（与运行器的一轮结束钩子同一个函数）
        quartz::vision::FlowEngine::applyParams(inst, trunk::kAction, psIdle, nullptr);      // 20261010 ZJH 临时参数恢复
        return rec.report.bOk;              // 20261010 ZJH 交回判定
    };
    for (int i = 0; i < 100; ++i) runOnce();   // 20261010 ZJH 预热 100 次
    std::vector<double> vecNode;                        // 20261010 ZJH 样本（μs）
    vecNode.reserve(static_cast<std::size_t>(nRuns));   // 20261010 ZJH 先占好
    bool bAllOk = true;                                 // 20261010 ZJH 每一轮都 OK 才算数（不 OK 说明没跑到计算，开销被低估）
    // 20261010 ZJH 计 nRuns 次
    for (int i = 0; i < nRuns; ++i) {
        t.start();                                                              // 20261010 ZJH 起
        bAllOk = runOnce() && bAllOk;                                           // 20261010 ZJH 被测
        vecNode.push_back(static_cast<double>(t.nsecsElapsed()) / 1000.0);     // 20261010 ZJH 纳秒 → 微秒
    }
    // 20261010 ZJH ③ ④ 端到端：触发中枢 → 运行器（节拍帧）→ 回复
    quartz::vision::StationDef st;                         // 20261010 ZJH 装配工位
    st.strName = QStringLiteral("装配1");                  // 20261010 ZJH 与运行时同名
    st.trigger = quartz::vision::TriggerMode::Software;   // 20261010 ZJH 软触发（中枢经 requestRun 触发）
    st.flow = generateTrunk(def, nullptr);                 // 20261010 ZJH 主干流程
    storeAssemblyDef(&st, def);                            // 20261010 ZJH 装配定义存进工位（装配工位的标志）
    quartz::vision::StationRunner runner(st, registry);    // 20261010 ZJH 运行器
    quartz::vision::FrameClock clock(st.strName, 10.0, quartz::abi::TriggerSource::Software);   // 20261010 ZJH 节拍器（软触发时每触发一次出一帧）
    clock.setAssemblyTick(true);                           // 20261010 ZJH 装配节拍帧（无像素）
    clock.start([&runner](const quartz::abi::FramePtr& p) { runner.queue().push(p); }, false, &strErr);   // 20261010 ZJH 帧进运行器队列
    runner.setTriggerFn([&clock] { return clock.tick(); });                                         // 20261010 ZJH 运行器触发 = 节拍器出一帧
    runner.setNodeStartFn([pRt](quint64 s, const QString& n) { pRt->noteNodeStart(s, n); });       // 20261010 ZJH 节点开始钩子
    runner.setRunDoneFn([pRt](const quartz::vision::RunRecord& r) { pRt->finishRun(r); });         // 20261010 ZJH 一轮结束钩子
    std::vector<double> vecE2e;    // 20261010 ZJH ③ 背靠背样本（μs）
    std::vector<double> vecIdle;   // 20261010 ZJH ④ 空闲后样本（μs）
    // 20261010 ZJH 运行器起得来才测（起不来时 ③ ④ 留空，报告里次数为 0）
    if (runner.start(&strErr)) {
        AsmRunnerPort port(&runner);       // 20261010 ZJH 中枢 → 运行器的口
        AsmTriggerHub hub(pRt, &port);     // 20261010 ZJH 触发中枢
        std::atomic<bool> bDone{false};    // 20261010 ZJH 回复到了
        hub.addListener([&bDone](const AsmCompletion&) { bDone.store(true); });   // 20261010 ZJH 回复时置位
        // 20261010 ZJH 测一组：bIdle = 每次触发前先空 6–15 ms（让运行器进入「没触发」的小睡）；前 nWarm 次预热不计
        auto measure = [&](bool bIdle, std::vector<double>& vec) {
            const int nWarm = 10;   // 20261010 ZJH 预热次数
            // 20261010 ZJH 预热 + 正式
            for (int i = 0; i < nE2e + nWarm; ++i) {
                if (bIdle) QThread::msleep(static_cast<unsigned long>(6 + (i * 7) % 10));   // 20261010 ZJH 空 6–15 ms，错开与小睡的相位
                bDone.store(false);           // 20261010 ZJH 清旗
                quint64 nReq = 0;             // 20261010 ZJH 请求号
                AsmErr eErr = AsmErr::None;   // 20261010 ZJH 拒绝原因
                QString strMsg;               // 20261010 ZJH 拒绝说明
                const qint64 nT0 = quartz::foundation::nowUs();   // 20261010 ZJH 触发时刻
                // 20261010 ZJH 被拒（上一轮还没完全放手）：稍等再来，这一次不计
                if (!hub.fire(AsmRequest{AsmAction::Compute, AsmSource::Plc, -1, 0}, &nReq, &eErr, &strMsg)) { QThread::msleep(1); continue; }
                while (!bDone.load()) QThread::yieldCurrentThread();                              // 20261010 ZJH 等回复
                if (i >= nWarm) vec.push_back(static_cast<double>(quartz::foundation::nowUs() - nT0));   // 20261010 ZJH 预热之后才计
                while (hub.busy()) QThread::yieldCurrentThread();                                 // 20261010 ZJH 等中枢完全放手再下一次
            }
        };
        measure(false, vecE2e);    // 20261010 ZJH ③ 背靠背
        measure(true, vecIdle);    // 20261010 ZJH ④ 空闲后
        runner.stop();             // 20261010 ZJH 停运行器
    }
    clock.stop();   // 20261010 ZJH 停节拍器
    // 20261014 ZJH Q12a-T4：原来这里量「参考：msleep(5) 实际时长」——运行器 Q10a 起空闲时改成等上膛（Q10a-R9），那一句小睡生产里已不存在，删掉（设计 §6、裁定 Q12a-R8）。
    // 20261014 ZJH Q12a-T4 ⑤ 节点数扫描：N 个「模板」桩（缺省只读一次图宽，不跑图像算子）连成一条链，经 FlowEngine::run 各跑 nRuns 次，
    // 看每节点的框架开销随 N 怎么涨（线性且每节点 ≤ 5 μs 就不动引擎）。没有模板插件时这一组整个不出（Q12a 评审 B-m7 更正：原写「行里次数为 0」）
    struct ScanRow {
        int  nNodes = 0;   // 20261014 ZJH 节点数
        Stat stat;         // 20261014 ZJH 每轮耗时统计（μs）
        bool bOk = true;   // 20261014 ZJH 每一轮都 OK
    };
    std::vector<ScanRow> vecScan;   // 20261014 ZJH 扫描结果
    // 20261031 ZJH 有模板插件才做节点数扫描
    if (registry.has(QStringLiteral("Template"))) {
        auto pScanFrame = std::make_shared<quartz::abi::Frame>();   // 20261014 ZJH 一帧 64×48 的小图（桩只读宽）
        pScanFrame->hoImage.GenImageConst("byte", 64, 48);          // 20261031 ZJH 生成全零的 64×48 字节图
        // 20261014 ZJH 四档节点数
        for (int nNodes : {1, 4, 16, 64}) {
            quartz::vision::Flow flow;   // 20261014 ZJH 一条链：模板1 → 模板2 → …
            // 20261031 ZJH 建 N 个模板桩，依次连成链
            for (int k = 1; k <= nNodes; ++k) {
                quartz::vision::FlowNode n;   // 20261014 ZJH 一个桩
                n.strName = QStringLiteral("模板%1").arg(k);  // 20261031 ZJH 节点名：模板1、模板2 …
                n.strType = QStringLiteral("Template");     // 20261031 ZJH 节点类型：模板
                flow.nodes.push_back(n);                    // 20261031 ZJH 收进流程
                if (k > 1) flow.edges.push_back(quartz::vision::FlowEdge{QStringLiteral("模板%1").arg(k - 1), n.strName, QString()});   // 20261014 ZJH 接在上一个后面
            }
            quartz::vision::FlowInstance scanInst;   // 20261014 ZJH 实例
            // 20261014 ZJH 实例化失败：记一行、跳过整组扫描（Q12a 评审 A-m9：参考项不能拖垮闸门——原来直接 return 2，① – ④ 与结论行都不打了）
            if (!quartz::vision::FlowEngine::instantiate(flow, registry, scanInst, &strErr)) {
                // 20261031 ZJH 报一行后放弃扫描
                out << "scan instantiate failed, scan skipped: " << strErr << "\n";
                vecScan.clear();   // 20261014 ZJH 已扫的几档也不报（不出半张表）
                break;
            }
            // 20261014 ZJH 跑一轮（不挂节点开始钩子：只量引擎本身）
            auto runScan = [&]() {
                quartz::abi::ResultTable table;     // 20261014 ZJH 本轮结果表
                quartz::abi::RunContext rc;         // 20261014 ZJH 运行上下文
                rc.frame = pScanFrame;              // 20261014 ZJH 桩要读图宽
                rc.pTable = &table;                 // 20261031 ZJH 关联结果表
                rc.pStop = &bStop;                  // 20261031 ZJH 关联停止标志
                rc.strStation = QStringLiteral("扫描");  // 20261031 ZJH 工位名，只用于标识
                return quartz::vision::FlowEngine::run(scanInst, rc, QString(), QString(), {}).bOk;   // 20261014 ZJH 这一轮是否全 OK
            };
            for (int i = 0; i < 100; ++i) runScan();   // 20261014 ZJH 预热 100 次
            std::vector<double> vecScanUs;             // 20261014 ZJH 样本（μs）
            vecScanUs.reserve(static_cast<std::size_t>(nRuns));  // 20261031 ZJH 预留 nRuns 个样本的空间
            bool bScanOk = true;                       // 20261014 ZJH 每一轮都 OK
            // 20261031 ZJH 正式量 nRuns 轮
            for (int i = 0; i < nRuns; ++i) {
                t.start();  // 20261031 ZJH 本轮计时开始
                bScanOk = runScan() && bScanOk;        // 20261031 ZJH 有一轮不 OK 就记为不全 OK
                // 20261031 ZJH 记本轮耗时（微秒）
                vecScanUs.push_back(static_cast<double>(t.nsecsElapsed()) / 1000.0);
            }
            // 20261031 ZJH 记下这一档的节点数、耗时统计与是否全 OK
            vecScan.push_back(ScanRow{nNodes, statOf(vecScanUs), bScanOk});
        }
    }
    const Stat sB = statOf(vecBase), sN = statOf(vecNode), sE = statOf(vecE2e), sI = statOf(vecIdle);   // 20261010 ZJH 各组统计
    const double dOver = sN.dMean - sB.dMean;   // 20261010 ZJH 每次触发多出的框架开销（闸门看这个）
    // 20261010 ZJH 构建类型：Debug 下的数没有意义，报告里点名
#ifdef QT_DEBUG
    const char* szBuild = "Debug";     // 20261010 ZJH 调试版
#else  // 20261031 ZJH 非调试构建
    const char* szBuild = "Release";   // 20261010 ZJH 正式版
#endif
    // 20261010 ZJH 一行表格：名称 | 次数 | 均值 | P99 | 最小
    auto row = [&out](const char* szName, std::size_t n, const Stat& s) {
        // 20261031 ZJH 一行：名称、次数、均值、P99、最小，耗时保留一位小数
        out << "| " << szName << " | " << n << " | " << QString::number(s.dMean, 'f', 1) << " | " << QString::number(s.dP99, 'f', 1) << " | " << QString::number(s.dMin, 'f', 1) << " |\n";
    };
    out << "| 项目 | 次数 | 均值 μs | P99 μs | 最小 μs |\n|---|---|---|---|---|\n";   // 20261010 ZJH 表头
    row("① 基线（直接调数学函数）", vecBase.size(), sB);                 // 20261010 ZJH ①
    row("② 节点（FlowEngine 跑主干「计算」）", vecNode.size(), sN);      // 20261010 ZJH ②
    row("③ 端到端·背靠背（中枢 → 运行器 → 回复）", vecE2e.size(), sE);  // 20261010 ZJH ③
    row("④ 端到端·空闲后触发", vecIdle.size(), sI);                       // 20261010 ZJH ④
    // 20261014 ZJH Q12a-T4 ⑤ 节点数扫描：每档一行（每轮），另起一张表报每节点
    for (const ScanRow& r : vecScan) {
        const QString strName = QStringLiteral("⑤ 节点数扫描 N=%1（每轮）").arg(r.nNodes);  // 20261031 ZJH 行名带上节点数
        row(strName.toUtf8().constData(), static_cast<std::size_t>(nRuns), r.stat);  // 20261031 ZJH 次数就是每档的轮数
    }
    // 20261031 ZJH 有扫描结果才出每节点表
    if (!vecScan.empty()) {
        out << "\n| 节点数 | 每轮均值 μs | 每节点 μs | 全 OK |\n|---|---|---|---|\n";   // 20261014 ZJH 每节点表
        // 20261031 ZJH 每档一行：节点数、每轮均值、每节点均值、是否全 OK
        for (const ScanRow& r : vecScan) {
            // 20261031 ZJH 每节点耗时 = 每轮均值除以节点数
            out << "| " << r.nNodes << " | " << QString::number(r.stat.dMean, 'f', 1) << " | " << QString::number(r.stat.dMean / r.nNodes, 'f', 2) << " | " << r.bOk << " |\n";
        }
    }
    // 20261010 ZJH 结论行：脚本与报告按 key=value 读
    out << "\nbuild=" << szBuild << " overhead_us=" << QString::number(dOver, 'f', 1) << " idle_extra_us=" << QString::number(sI.dMean - sE.dMean, 'f', 1)
        << " allOk=" << bAllOk << " verdict=" << (dOver <= 1000.0 && bAllOk ? "PASS" : "FAIL") << "\n";
    out.flush();                                           // 20261010 ZJH 冲出去
    return (dOver <= 1000.0 && bAllOk) ? 0 : 1;            // 20261010 ZJH 闸门过 = 0，不过 = 1
}
