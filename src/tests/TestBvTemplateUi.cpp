// 20261007 ZJH BetterVision 对位复刻 P2-5a 评审修正：「BV 模板」条与编辑器的界面冒烟用例（正式 doctest，不是一次性驱动程序）。
//
// 为什么起子进程：本测试进程只有 QCoreApplication（TestMain.cpp），构造任何 QWidget 都会断言退出；把整个测试二进制升级成 QApplication
// 会连带要求平台插件、并让几百条纯逻辑用例都背上界面的初始化。这里照 CrashGuard 用例的做法：用自己这个 exe 带 `--ui-child <场景> <根目录>`
// 起一个子进程（TestMain 拦下、不进 doctest），子进程里造 QApplication（offscreen 平台，不开真窗口）、一份内存方案与真编辑器
// （FlowEditController + 真插件注册表 + 组合根钩子），按场景驱动「BV 模板」条（与用户点控件同一条路：BvTemplateBar::editFineCell / chooseTarget），
// 把结论打到标准输出（PASS / FAIL 行），用 std::_Exit 退出（Debug 版析构期断言会弹模态框挂死，见 memory qt-ui-smoke-harness-pitfalls）。
// 父进程只看退出码与输出。子进程的根目录一律临时目录（memory test-child-process-must-use-temp-root：不碰 build/Debug 下用户现场的日志与配方）。
//
// 场景：
//   c2-bool        评审 C2：精定位表勾布尔格（dualEdge）——原来 itemChanged 回调里同步重摆整张表、删掉正在改的那一项，Qt 在回调返回后
//                  还读它的父指针（释放后使用，Debug 堆 0xDD 填充下必崩）；修后不崩且值写回品种模板
//   c1-empty-key   评审 C1：缓冲按品种 0 对齐之后 PLC 切品种 1——键名为空的外部提交（模板设置窗口训练 / 撤回）不写回任何品种；
//                  带模板级键的外部提交只写回缓冲载入的那一份（品种 0），品种 1 逐字不变
//   m7-inplace     评审 m7：改一格之后精定位表原地改值（同一项、折着的组照旧折着）
//   m9-busy        评审 m9：对位指令进行中改精定位——写回推迟到指令结束、条上说一句，结束后写回
//   m2-stations    评审 m2：方案换了、编辑区载着的工位没了——工位下拉刷新只重填，不发 stationSwitched
//   m10-width      评审 m10：「BV 模板」条 / 编辑区的 minimumSizeHint 对本机逻辑屏宽（实测值打进输出）
#include <doctest/doctest.h>

#include "AlignConfig.h"         // quartz::align::AlignConfig：节点 → BV 工位
#include "AlignDataStore.h"      // quartz::align::AlignDataStore：当前品种
#include "BvTemplateBar.h"       // 被测：「BV 模板」条
#include "BvTemplateEdit.h"      // 被测：逻辑层（品种模板读写）
#include "BvTemplateWiring.h"    // 组合根钩子
#include "EditorToolBar.h"       // 编辑器顶栏（场景 m2 看工位下拉）
#include "FlowEditController.h"  // 被测：编辑器
#include "Paths.h"               // 子进程根目录
#include "PermGuard.h"           // 工程师登录（改模板要「改参数」能力）
#include "PluginHost.h"          // 插件注册表
#include "Solution.h"            // 内存方案
#include "ToolRegistry.h"        // 注册表

#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTreeWidgetItem>   // 场景 m7：精定位表的一项
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>

#ifdef _WIN32
#include <crtdbg.h>    // 20261007 ZJH Debug CRT 的报告方式（断言不弹框）
#include <windows.h>   // 20261007 ZJH SetErrorMode：崩溃不弹 WER 对话框（父进程拿退出码）
#endif

using namespace quartz::ui;
namespace qv = quartz::vision;
namespace qa = quartz::align;

namespace {

// ============================================================================
// 20261007 ZJH 子进程一侧
// ============================================================================

constexpr const char* kSt = "S1";   // 20261007 ZJH 工位名（ASCII：命令行与日志里好认）
bool g_bEngineBusy = false;         // 20261007 ZJH 场景 m9：对位引擎「在执行指令」的开关（钩子读它）

// 20261007 ZJH 节点名（中文：与产线一致；只在进程内用，不过命令行）
QString nodeName() { return QStringLiteral("目标"); }

// 20261007 ZJH 一份区域模板（工具类型 102：精定位表里有布尔格 dualEdge）
QJsonObject uiTpl(const QString& strRef, double r1, double c1, double r2, double c2) {
    QJsonObject o;                                                                       // 20261007 ZJH 输出
    o.insert(QStringLiteral("mode"), QStringLiteral("region"));                          // 20261007 ZJH 区域方式
    o.insert(QStringLiteral("refImage"), strRef);                                        // 20261007 ZJH 训练图（不必真在：只看参数）
    o.insert(QStringLiteral("modelRoi"), QJsonObject{{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}});   // 20261007 ZJH 训练框
    o.insert(QStringLiteral("toolType"), QStringLiteral("102"));                         // 20261007 ZJH 线定位（有精定位段）
    return o;                                                                            // 20261007 ZJH 交回
}

// 20261007 ZJH 紧凑 JSON
QString uiCompact(const QJsonObject& o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }

// 20261007 ZJH 子进程的整套被测环境：方案、注册表、运行数据、编辑器
struct UiRig {
    qv::ToolRegistry registry;                         // 20261007 ZJH 插件注册表
    qv::Solution sol;                                  // 20261007 ZJH 内存方案
    std::unique_ptr<qa::AlignDataStore> pStore;        // 20261007 ZJH 对位运行数据（品种 0 / 1）
    std::unique_ptr<FlowEditController> pEditor;       // 20261007 ZJH 编辑器（堆上：_Exit 前不析构）
    QJsonObject oP0, oP1;                              // 20261007 ZJH 两个品种的模板 0（初值）

    // 20261007 ZJH 建环境；失败 *pErr 说原因
    bool setUp(const QString& strRoot, QString* pErr) {
        qv::PluginHost host;                                                             // 20261007 ZJH 插件宿主
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);   // 20261007 ZJH 真插件
        oP0 = uiTpl(QStringLiteral("a.png"), 50, 60, 150, 200);                          // 20261007 ZJH 品种 0
        oP1 = uiTpl(QStringLiteral("b.png"), 70, 80, 170, 220);                          // 20261007 ZJH 品种 1
        qv::StationDef st;                                                               // 20261007 ZJH 工位
        st.strName = QString::fromLatin1(kSt);
        st.strExecutor = QStringLiteral("local");                                        // 20261007 ZJH 本机执行（编辑器只编本机工位）
        qv::FlowNode node;                                                               // 20261007 ZJH BV 粗定位节点
        node.strName = nodeName();
        node.strType = bvRoughLocateType();
        const QVariantMap mTop = oP0.toVariantMap();                                     // 20261007 ZJH 顶层 = 品种 0 模板 0（导入口径）
        for (auto it = mTop.cbegin(); it != mTop.cend(); ++it) node.params.set(it.key(), it.value());   // 20261007 ZJH 逐键铺顶层
        node.params.set(bvKeyProducts(), uiCompact(QJsonObject{{"0", oP0}, {"1", oP1}}));   // 20261007 ZJH 品种模板
        st.flow.nodes.push_back(node);
        sol.stations.push_back(st);
        // 20261007 ZJH 对位：BV 工位 WS0 的位置 0 目标 = 本节点
        qa::AlignWorkstationConfig ws;                                                   // 20261007 ZJH BV 工位
        ws.strName = QStringLiteral("WS0");
        ws.nPositionNum = 2;
        ws.comm.strChannel = QStringLiteral("plc");
        qa::AlignPositionConfig p0;                                                      // 20261007 ZJH 位置 0
        p0.nIndex = 0;
        p0.strStation = QString::fromLatin1(kSt);
        p0.target.strNode = nodeName();
        ws.vecPositions = {p0};
        qa::AlignConfig cfg;                                                             // 20261007 ZJH align 段
        cfg.vecWorkstations.push_back(ws);
        sol.align = cfg.toJson();
        pStore = std::make_unique<qa::AlignDataStore>(qa::AlignDataStore::dirFor(strRoot + QStringLiteral("/align"), QStringLiteral("WS0")), ws.storeShape());   // 20261007 ZJH 运行数据
        if (!pStore->load(pErr) || !pStore->ensureProductCount(2, pErr) || !pStore->setCurrentIndex(0, pErr)) return false;   // 20261007 ZJH 两个品种、当前 0
        PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);          // 20261007 ZJH 工程师（有「改参数」）
        pEditor = std::make_unique<FlowEditController>(sol, registry, strRoot + QStringLiteral("/sol.json"));   // 20261007 ZJH 真编辑器
        qa::AlignDataStore* pRaw = pStore.get();                                         // 20261007 ZJH 钩子用
        BvTemplateHooks hooks = quartz::app::makeBvTemplateHooks([pRaw](const QString& strWs) -> qa::AlignDataStore* {
            return strWs == QStringLiteral("WS0") ? pRaw : nullptr;                      // 20261007 ZJH 只有 WS0
        });
        hooks.fnEngineBusy = [](const QString&) { return g_bEngineBusy; };               // 20261007 ZJH 场景 m9 控制引擎忙不忙
        pEditor->setBvTemplateHooks(hooks, &quartz::app::bvTransferActive, &quartz::app::bvTransferWorkImage);   // 20261007 ZJH 组合根钩子
        pEditor->openStation(QString::fromLatin1(kSt), nodeName());                      // 20261007 ZJH 切工位、选中节点（缓冲对齐）
        return true;                                                                     // 20261007 ZJH 成功
    }
    // 20261007 ZJH 品种 k 模板 0 的原文（紧凑 JSON；没有空串）
    QString productText(int k) const {
        BvProductSets sets;                                                              // 20261007 ZJH 解析结果
        const qv::FlowNode* pNode = sol.station(QString::fromLatin1(kSt))->flow.node(nodeName());   // 20261007 ZJH 节点
        bvParseProducts(pNode->params.value(bvKeyProducts()).toString(), &sets, nullptr);   // 20261007 ZJH 解析
        return sets.contains(k) ? uiCompact(sets.value(k)) : QString();                  // 20261007 ZJH 原文
    }
    // 20261007 ZJH 处理事件 nMs 毫秒（排队的信号、单发定时器都跑掉；deleteLater 也执行）
    static void pump(int nMs) {
        QElapsedTimer t;                                                                 // 20261007 ZJH 计时
        t.start();
        while (t.elapsed() < nMs) {                                                      // 20261007 ZJH 到时为止
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);                  // 20261007 ZJH 跑事件
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);         // 20261007 ZJH deleteLater 也执行（不跑 exec 时不会自己执行）
        }
    }
};

// 20261007 ZJH 一条结论：打出去、计数
struct Verdict {
    int nFail = 0;                                                                       // 20261007 ZJH 失败数
    void check(bool bOk, const char* szWhat) {
        std::printf("%s %s\n", bOk ? "ok  " : "FAIL", szWhat);                           // 20261007 ZJH 一行
        std::fflush(stdout);                                                             // 20261007 ZJH 立刻落出（随后可能崩）
        if (!bOk) ++nFail;                                                               // 20261007 ZJH 计数
    }
};

// 20261007 ZJH 场景 C2：勾布尔格不崩、值写回品种 0
int scenarioC2(UiRig& rig) {
    Verdict v;                                                                           // 20261007 ZJH 结论
    BvTemplateBar* pBar = rig.pEditor->bvTemplateBar();                                  // 20261007 ZJH 条
    v.check(pBar && pBar->isVisibleTo(pBar->parentWidget()), "bar shown for BV node");   // 20261007 ZJH 条露面
    v.check(pBar && pBar->fineRowCount() > 0, "fine table filled (toolType 102)");       // 20261007 ZJH 精定位表有行
    if (v.nFail) return 1;                                                               // 20261007 ZJH 前提不成立
    std::printf("editing lines[0].dualEdge\n");                                          // 20261007 ZJH 崩的话最后一行是它
    std::fflush(stdout);
    v.check(pBar->editFineCell(QStringLiteral("lines[0].dualEdge"), QStringLiteral("1")), "cell found");   // 20261007 ZJH 勾上（原来在这里释放后使用）
    UiRig::pump(300);                                                                    // 20261007 ZJH 排队的写回跑掉
    const QString strP0 = rig.productText(0);                                            // 20261007 ZJH 品种 0
    v.check(strP0.contains(QStringLiteral("\\\"dualEdge\\\":true")), "product 0 fine has dualEdge true");   // 20261007 ZJH 写回了（fine 是 JSON 文本，引号转义）
    v.check(rig.productText(1) == uiCompact(rig.oP1), "product 1 untouched");            // 20261007 ZJH 品种 1 不动
    // 20261007 ZJH 再勾回去一次（表已重摆过：第二次同样不崩）
    v.check(pBar->editFineCell(QStringLiteral("lines[0].dualEdge"), QStringLiteral("0")), "cell found again");
    UiRig::pump(300);                                                                    // 20261007 ZJH 跑掉
    v.check(rig.productText(0).contains(QStringLiteral("\\\"dualEdge\\\":false")), "product 0 fine has dualEdge false");
    return v.nFail == 0 ? 0 : 1;                                                         // 20261007 ZJH 0 = 全过
}

// 20261007 ZJH 场景 C1：键名为空的外部提交不写回；PLC 切品种之后带键的写回只进缓冲载入的那一份
int scenarioC1(UiRig& rig) {
    Verdict v;                                                                           // 20261007 ZJH 结论
    const QString strSt = QString::fromLatin1(kSt);                                      // 20261007 ZJH 工位
    const QString strP0 = rig.productText(0), strP1 = rig.productText(1);                // 20261007 ZJH 两个品种的原文
    QString strErr;                                                                      // 20261007 ZJH 原因
    v.check(rig.pStore->setCurrentIndex(1, &strErr), "PLC switched product to 1");       // 20261007 ZJH FSPC 切品种 1
    QStringList lstFixes;                                                                // 20261007 ZJH 钳位说明（不用）
    // 20261007 ZJH 模板设置窗口里训练 / 撤回之类：直写缓冲后发键名为空的提交
    v.check(rig.sol.setParam(strSt, nodeName(), QStringLiteral("modelRoi"), QVariantMap{{"r1", 11.0}, {"c1", 12.0}, {"r2", 111.0}, {"c2", 112.0}},
                             rig.registry, &strErr, &lstFixes), "buffer edited directly");
    rig.pEditor->onExternalParamCommitted(strSt, nodeName(), QString());                 // 20261007 ZJH 键名为空
    UiRig::pump(100);
    v.check(rig.productText(0) == strP0, "empty-key commit: product 0 untouched");      // 20261007 ZJH 不写回
    v.check(rig.productText(1) == strP1, "empty-key commit: product 1 untouched");      // 20261007 ZJH 不写回（原来写进了品种 1）
    // 20261007 ZJH 属性面板一类带键的提交：写回缓冲载入的那一份（品种 0），品种 1 逐字不变
    v.check(rig.sol.setParam(strSt, nodeName(), QStringLiteral("modelRoi"), QVariantMap{{"r1", 13.0}, {"c1", 14.0}, {"r2", 113.0}, {"c2", 114.0}},
                             rig.registry, &strErr, &lstFixes), "buffer edited again");
    rig.pEditor->onExternalParamCommitted(strSt, nodeName(), QStringLiteral("modelRoi"));   // 20261007 ZJH 带键
    UiRig::pump(100);
    v.check(rig.productText(1) == strP1, "keyed commit: product 1 untouched");          // 20261007 ZJH 品种 1 不动
    v.check(rig.productText(0).contains(QStringLiteral("\"r1\":13")), "keyed commit: product 0 got the edit");   // 20261007 ZJH 品种 0 拿到
    return v.nFail == 0 ? 0 : 1;                                                         // 20261007 ZJH 0 = 全过
}

// 20261007 ZJH 场景 m7：改一格之后精定位表原地改值（那一项还是原来那个对象、带着做的记号），不整表重建
int scenarioM7(UiRig& rig) {
    Verdict v;                                                                           // 20261007 ZJH 结论
    BvTemplateBar* pBar = rig.pEditor->bvTemplateBar();                                  // 20261007 ZJH 条
    QTreeWidgetItem* pItem = pBar->fineItem(QStringLiteral("lines[0].caliperNum"));      // 20261007 ZJH 卡尺数那一格
    v.check(pItem != nullptr, "caliperNum row present");
    if (!pItem) return 1;                                                                // 20261007 ZJH 前提不成立
    constexpr int kMarkRole = Qt::UserRole + 50;                                         // 20261007 ZJH 记号角色（条自己不用）
    pItem->setData(0, kMarkRole, QStringLiteral("mark"));                                // 20261007 ZJH 做个记号（重建的新项不会有它；比指针可靠——新项可能落在同一地址）
    QTreeWidgetItem* pGroup = pBar->fineItem(QStringLiteral("lines[1]"));                // 20261007 ZJH 第二条线的组行
    if (pGroup) pGroup->setExpanded(false);                                              // 20261007 ZJH 用户折起来
    v.check(pBar->editFineCell(QStringLiteral("lines[0].caliperNum"), QStringLiteral("31")), "cell found");   // 20261007 ZJH 改一格
    UiRig::pump(300);                                                                    // 20261007 ZJH 写回跑掉
    QTreeWidgetItem* pAfter = pBar->fineItem(QStringLiteral("lines[0].caliperNum"));     // 20261007 ZJH 改完之后的那一格
    v.check(pAfter && pAfter->data(0, kMarkRole).toString() == QStringLiteral("mark"), "same item kept (updated in place)");   // 20261007 ZJH 原地改值
    v.check(pAfter && pAfter->text(1) == QStringLiteral("31"), "value shown 31");        // 20261007 ZJH 值跟上
    QTreeWidgetItem* pGroupAfter = pBar->fineItem(QStringLiteral("lines[1]"));           // 20261007 ZJH 组行
    v.check(!pGroupAfter || !pGroupAfter->isExpanded(), "collapsed group stays collapsed");   // 20261007 ZJH 折着的还折着
    v.check(rig.productText(0).contains(QStringLiteral("\\\"caliperNum\\\":31")), "product 0 got caliperNum 31");   // 20261007 ZJH 写回了
    return v.nFail == 0 ? 0 : 1;                                                         // 20261007 ZJH 0 = 全过
}

// 20261007 ZJH 场景 m9：对位指令进行中改精定位——写回推迟到指令结束（条上说一句），结束后写回
int scenarioM9(UiRig& rig) {
    Verdict v;                                                                           // 20261007 ZJH 结论
    BvTemplateBar* pBar = rig.pEditor->bvTemplateBar();                                  // 20261007 ZJH 条
    const QString strP0 = rig.productText(0);                                            // 20261007 ZJH 品种 0 原文
    g_bEngineBusy = true;                                                                // 20261007 ZJH 引擎在执行指令
    v.check(pBar->editFineCell(QStringLiteral("lines[0].caliperNum"), QStringLiteral("27")), "cell found");   // 20261007 ZJH 改一格
    UiRig::pump(400);                                                                    // 20261007 ZJH 排队的跑掉（推迟的轮询也跑几次）
    v.check(rig.productText(0) == strP0, "busy: product 0 not written yet");             // 20261007 ZJH 还没写回
    v.check(pBar->statusText().contains(QStringLiteral("对位指令进行中")), "busy: bar says deferred");   // 20261007 ZJH 条上说了
    g_bEngineBusy = false;                                                               // 20261007 ZJH 指令结束
    UiRig::pump(500);                                                                    // 20261007 ZJH 轮询看到不忙了
    v.check(rig.productText(0).contains(QStringLiteral("\\\"caliperNum\\\":27")), "idle: product 0 written");   // 20261007 ZJH 写回了
    v.check(!pBar->statusText().contains(QStringLiteral("对位指令进行中")), "idle: bar no longer says deferred");   // 20261007 ZJH 条上不再说
    return v.nFail == 0 ? 0 : 1;                                                         // 20261007 ZJH 0 = 全过
}

// 20261007 ZJH 场景 m2：方案换了、编辑区载着的工位没了——refreshStationList 只重填下拉，不发 stationSwitched、不就地换工位
int scenarioM2(UiRig& rig) {
    Verdict v;                                                                           // 20261007 ZJH 结论
    int nSwitched = 0;                                                                   // 20261007 ZJH stationSwitched 发了几次
    QObject::connect(rig.pEditor.get(), &FlowEditController::stationSwitched, rig.pEditor.get(), [&nSwitched](const QString&) { ++nSwitched; });
    qv::StationDef st2;                                                                  // 20261007 ZJH 新方案里的工位
    st2.strName = QStringLiteral("S2");
    st2.strExecutor = QStringLiteral("local");
    rig.sol.stations = {st2};                                                            // 20261007 ZJH S1 没了（换型 / 导入）
    rig.pEditor->refreshStationList();                                                   // 20261007 ZJH 宿主在左栏重铺之前调到这里
    UiRig::pump(100);
    v.check(nSwitched == 0, "no stationSwitched from host path");                        // 20261007 ZJH 原来就地换工位并发信号
    EditorToolBar* pTb = rig.pEditor->findChild<EditorToolBar*>();                       // 20261007 ZJH 编辑器顶栏
    v.check(pTb && pTb->stations() == QStringList{QStringLiteral("S2")}, "dropdown refilled to S2");   // 20261007 ZJH 下拉按新方案
    return v.nFail == 0 ? 0 : 1;                                                         // 20261007 ZJH 0 = 全过
}

// 20261007 ZJH 场景 m10：「BV 模板」条的最小宽度不随长文字撑宽（量 minimumSizeHint 对本机逻辑屏宽 1707，memory qt-fullscreen-window-outgrows-screen）
int scenarioM10(UiRig& rig) {
    Verdict v;                                                                           // 20261007 ZJH 结论
    BvTemplateBar* pBar = rig.pEditor->bvTemplateBar();                                  // 20261007 ZJH 条
    pBar->showMessage(QString(400, QChar(0x54C1)), true);                                // 20261007 ZJH 状态行塞一段 400 字的长话
    const int nBar = pBar->minimumSizeHint().width();                                    // 20261007 ZJH 条的最小宽
    const int nEditor = rig.pEditor->minimumSizeHint().width();                          // 20261007 ZJH 整个编辑区的最小宽
    std::printf("bar minimumSizeHint %d, editor minimumSizeHint %d (screen 1707)\n", nBar, nEditor);   // 20261007 ZJH 实测值进日志
    v.check(nBar < 420, "bar min width < 420");                                          // 20261007 ZJH 右栏放得下
    v.check(nEditor < 1707, "editor min width < logical screen width 1707");             // 20261007 ZJH 不把全屏主窗口撑出屏幕
    return v.nFail == 0 ? 0 : 1;                                                         // 20261007 ZJH 0 = 全过
}

// 20261007 ZJH 场景表
using ScenarioFn = std::function<int(UiRig&)>;
const QHash<QString, ScenarioFn>& scenarios() {
    static const QHash<QString, ScenarioFn> s_map{                                       // 20261007 ZJH 只建一次
        {QStringLiteral("c2-bool"), scenarioC2},                                         // 20261007 ZJH C2
        {QStringLiteral("c1-empty-key"), scenarioC1},                                    // 20261007 ZJH C1
        {QStringLiteral("m7-inplace"), scenarioM7},                                      // 20261007 ZJH m7
        {QStringLiteral("m9-busy"), scenarioM9},                                         // 20261007 ZJH m9
        {QStringLiteral("m2-stations"), scenarioM2},                                     // 20261007 ZJH m2
        {QStringLiteral("m10-width"), scenarioM10}};                                     // 20261007 ZJH m10
    return s_map;                                                                        // 20261007 ZJH 交回
}

// ============================================================================
// 20261007 ZJH 父进程一侧：起子进程、拿退出码与输出
// ============================================================================
int runUiChildProcess(const QString& strScenario, QString* pOut) {
    QTemporaryDir root;                                                                  // 20261007 ZJH 子进程的根目录（用完即删）
    if (!root.isValid()) return -100;                                                    // 20261007 ZJH 建不出来
    QProcess proc;                                                                       // 20261007 ZJH 子进程
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();                  // 20261007 ZJH 继承环境
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));          // 20261007 ZJH 不开真窗口
    env.insert(QStringLiteral("QT_QPA_FONTDIR"), QStringLiteral("C:/Windows/Fonts"));    // 20261007 ZJH offscreen 下有中文字体
    proc.setProcessEnvironment(env);
    proc.setProcessChannelMode(QProcess::MergedChannels);                                // 20261007 ZJH 标准输出与错误合并
    proc.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--ui-child"), strScenario, root.path()});   // 20261007 ZJH 用自己这个 exe
    if (!proc.waitForStarted(10000)) return -101;                                        // 20261007 ZJH 起不来
    if (!proc.waitForFinished(120000)) {                                                 // 20261007 ZJH 2 分钟没完：挂住了（模态框之类）
        proc.kill();                                                                     // 20261007 ZJH 杀掉
        proc.waitForFinished(5000);
        *pOut = QString::fromLocal8Bit(proc.readAll()) + QStringLiteral("\n<timeout>");  // 20261007 ZJH 已有的输出
        return -102;                                                                     // 20261007 ZJH 超时
    }
    *pOut = QString::fromLocal8Bit(proc.readAll());                                      // 20261007 ZJH 输出
    if (proc.exitStatus() != QProcess::NormalExit) return -103;                          // 20261007 ZJH 崩了
    return proc.exitCode();                                                              // 20261007 ZJH 退出码
}

}  // namespace

// 20261007 ZJH 子进程入口（TestMain 见到 --ui-child 就调它，不进 doctest）。argv[2] = 场景，argv[3] = 根目录
int runUiChild(int argc, char** argv) {
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);                        // 20261007 ZJH 崩溃不弹框（父进程拿退出码）
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);                        // 20261007 ZJH abort 不弹框
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);                                   // 20261007 ZJH CRT 断言写标准错误、不弹框
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif
    if (argc < 4) return 90;                                                             // 20261007 ZJH 参数不够
    qputenv("QT_QPA_PLATFORM", "offscreen");                                             // 20261007 ZJH 父进程没给也不开真窗口
    QApplication app(argc, argv);                                                        // 20261007 ZJH 界面进程
    QCoreApplication::setOrganizationName(QStringLiteral("QuartzUiChildTest"));          // 20261007 ZJH 设置写到别处（不碰用户的 HKCU\Software\Quartz）
    QCoreApplication::setApplicationName(QStringLiteral("QuartzUiChildTest"));
    const QString strScenario = QString::fromLocal8Bit(argv[2]);                         // 20261007 ZJH 场景
    const QString strRoot = QString::fromLocal8Bit(argv[3]);                             // 20261007 ZJH 根目录
    quartz::foundation::Paths::setRoot(strRoot);                                         // 20261007 ZJH 日志、资产都落临时目录
    const auto it = scenarios().constFind(strScenario);                                  // 20261007 ZJH 找场景
    if (it == scenarios().constEnd()) {                                                  // 20261007 ZJH 不认识
        std::printf("FAIL unknown scenario\n");
        std::fflush(stdout);
        std::_Exit(91);
    }
    UiRig* pRig = new UiRig();                                                           // 20261007 ZJH 故意不释放（_Exit 退出，不走析构）
    QString strErr;                                                                      // 20261007 ZJH 原因
    if (!pRig->setUp(strRoot, &strErr)) {                                                // 20261007 ZJH 环境建不起来
        std::printf("FAIL setup: %s\n", strErr.toLocal8Bit().constData());
        std::fflush(stdout);
        std::_Exit(92);
    }
    UiRig::pump(200);                                                                    // 20261007 ZJH 开工位之后的排队事件跑掉
    const int nRc = it.value()(*pRig);                                                   // 20261007 ZJH 跑场景
    std::printf("%s %s\n", nRc == 0 ? "PASS" : "FAIL", argv[2]);                         // 20261007 ZJH 总结论
    std::fflush(stdout);
    std::_Exit(nRc);                                                                     // 20261007 ZJH 不走析构
}

TEST_CASE("P2-5a 评审 C2 精定位表勾布尔格（dualEdge）不崩、值写回品种模板（Debug 下原来 itemChanged 回调里删掉正在改的项，释放后使用）") {
    QString strOut;                                                                      // 20261007 ZJH 子进程输出
    const int nRc = runUiChildProcess(QStringLiteral("c2-bool"), &strOut);               // 20261007 ZJH 起子进程
    INFO(strOut.toStdString());
    CHECK(nRc == 0);                                                                     // 20261007 ZJH 正常退出且全过
    CHECK(strOut.contains(QStringLiteral("PASS c2-bool")));
}

TEST_CASE("P2-5a 评审 C1 编辑器：PLC 切品种之后键名为空的外部提交不写回任何品种，带键的只写回缓冲载入的那一份") {
    QString strOut;                                                                      // 20261007 ZJH 子进程输出
    const int nRc = runUiChildProcess(QStringLiteral("c1-empty-key"), &strOut);          // 20261007 ZJH 起子进程
    INFO(strOut.toStdString());
    CHECK(nRc == 0);                                                                     // 20261007 ZJH 正常退出且全过
    CHECK(strOut.contains(QStringLiteral("PASS c1-empty-key")));
}

TEST_CASE("P2-5a 评审 m7 精定位表改一格之后原地改值（同一项、折着的组照旧折着），不整表重建") {
    QString strOut;                                                                      // 20261007 ZJH 子进程输出
    const int nRc = runUiChildProcess(QStringLiteral("m7-inplace"), &strOut);            // 20261007 ZJH 起子进程
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS m7-inplace")));
}

TEST_CASE("P2-5a 评审 m9 对位指令进行中改模板：写回推迟到指令结束、条上说一句，结束后写回") {
    QString strOut;                                                                      // 20261007 ZJH 子进程输出
    const int nRc = runUiChildProcess(QStringLiteral("m9-busy"), &strOut);               // 20261007 ZJH 起子进程
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS m9-busy")));
}

TEST_CASE("P2-5a 评审 m2 方案换了、编辑区载着的工位没了：工位下拉刷新只重填，不在宿主路径上发 stationSwitched、不就地换工位") {
    QString strOut;                                                                      // 20261007 ZJH 子进程输出
    const int nRc = runUiChildProcess(QStringLiteral("m2-stations"), &strOut);           // 20261007 ZJH 起子进程
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS m2-stations")));
}

TEST_CASE("P2-5a 评审 m10 「BV 模板」条与编辑区的最小宽度不被长文字撑宽（minimumSizeHint 对本机逻辑屏宽）") {
    QString strOut;                                                                      // 20261007 ZJH 子进程输出
    const int nRc = runUiChildProcess(QStringLiteral("m10-width"), &strOut);             // 20261007 ZJH 起子进程
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS m10-width")));
}
