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
#include "ToolWorkspace.h"   // 20261021 ZJH Q17：说明栏的「BV 模板」页
#include <QTabWidget>

#include "AlignConfig.h"         // quartz::align::AlignConfig：节点 → BV 工位
#include "AlignDataStore.h"      // quartz::align::AlignDataStore：当前品种
#include "AlignProductOps.h"     // 20261007 ZJH 复审 Minor 10：PLC 品种动作（组合根那一跳）
#include "BvTemplateBar.h"       // 被测：「BV 模板」条
#include "BvTemplateEdit.h"      // 被测：逻辑层（品种模板读写）
#include "BvTemplateWiring.h"    // 组合根钩子
#include "EditorToolBar.h"       // 编辑器顶栏（场景 m2 看工位下拉）
#include "FlowEditController.h"  // 被测：编辑器
#include "Logger.h"              // 20261007 ZJH 复审：子进程里收审计行
#include "Paths.h"               // 子进程根目录
#include "PermGuard.h"           // 工程师登录（改模板要「改参数」能力）
#include "PluginHost.h"          // 插件注册表
#include "PropertyPanel.h"       // 20261007 ZJH 复审 Minor 3：属性面板（点「训练」）
#include "UndoSession.h"         // 20261025 ZJH P2-b4c 场景 undo：方案会话的撤销栈
#include "Solution.h"            // 内存方案
#include "ToolRegistry.h"        // 注册表

#include <QApplication>
#include <QComboBox>         // 20261007 ZJH 复审 Minor 11：编辑器顶栏的工位下拉
#include <QCoreApplication>
#include <QMutex>            // 20261007 ZJH 复审：审计收集器的锁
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
bool g_bEngineBusy = false;         // 20261007 ZJH 场景 m9：对位引擎「在执行指令」的开关（钩子读它）；20261007 ZJH 复审：专指 BV 工位 WS0
bool g_bBusyWs1 = false;            // 20261007 ZJH 复审 M-A：BV 工位 WS1（第二个节点所在）的引擎忙不忙

// 20261007 ZJH 节点名（中文：与产线一致；只在进程内用，不过命令行）
QString nodeName() { return QStringLiteral("目标"); }
// 20261007 ZJH 复审 M-A：第二个 BV 粗定位节点（映射在另一个 BV 工位 WS1，引擎忙不忙各管各的）
QString nodeB() { return QStringLiteral("第二目标"); }

// 20261007 ZJH 复审：子进程里收审计行（日志单例接一个内存收集器；子进程 _Exit 退出，不复位）
struct ChildAuditSink : quartz::foundation::ILogSink {
    void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
    QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }   // 20261007 ZJH 拷一份
    mutable QMutex mutex;   // 20261007 ZJH 护 lines
    QStringList lines;      // 20261007 ZJH 收到的行
};
std::shared_ptr<ChildAuditSink> g_pAudit;   // 20261007 ZJH 收集器（setUp 时接上）

// 20261007 ZJH 审计行里同时含这两段文字的条数
int auditCount(const QString& strA, const QString& strB = QString()) {
    quartz::foundation::Logger::instance().flush();                                      // 20261007 ZJH 等写线程排空
    int n = 0;                                                                           // 20261007 ZJH 计数
    if (!g_pAudit) return 0;                                                             // 20261007 ZJH 没接上
    for (const QString& s : g_pAudit->snapshot()) {                                      // 20261007 ZJH 逐行
        if (s.contains(QStringLiteral("audit")) && s.contains(strA) && (strB.isEmpty() || s.contains(strB))) ++n;   // 20261007 ZJH 命中
    }
    return n;                                                                            // 20261007 ZJH 交回
}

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
    QJsonObject oB0, oB1;                              // 20261007 ZJH 复审 M-A：第二个节点两个品种的模板 0（初值）
    BvTemplateHooks hooks;                             // 20261007 ZJH 复审 Minor 10：编辑器那一套钩子（品种动作另起的无状态编辑器也用它）

    // 20261007 ZJH 建环境；失败 *pErr 说原因
    bool setUp(const QString& strRoot, QString* pErr) {
        // 20261007 ZJH 复审：日志单例接上内存收集器（审计行「未写回」要核），日志落临时根目录
        g_pAudit = std::make_shared<ChildAuditSink>();                                   // 20261007 ZJH 收集器
        quartz::foundation::Logger::instance().addSink(g_pAudit);                        // 20261007 ZJH 接上（启动前）
        quartz::foundation::LoggerConfig logCfg;                                         // 20261007 ZJH 日志配置
        logCfg.strDir = strRoot + QStringLiteral("/logs");                               // 20261007 ZJH 临时目录（不碰用户现场的 audit.log）
        quartz::foundation::Logger::instance().start(logCfg);                            // 20261007 ZJH 启动（失败也不挡：只是收不到审计，相应用例会红）
        qv::PluginHost host;                                                             // 20261007 ZJH 插件宿主
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);   // 20261007 ZJH 真插件
        oP0 = uiTpl(QStringLiteral("a.png"), 50, 60, 150, 200);                          // 20261007 ZJH 品种 0
        oP1 = uiTpl(QStringLiteral("b.png"), 70, 80, 170, 220);                          // 20261007 ZJH 品种 1
        oB0 = uiTpl(QStringLiteral("c.png"), 30, 40, 130, 180);                          // 20261007 ZJH 复审 M-A：第二个节点的品种 0
        oB1 = uiTpl(QStringLiteral("d.png"), 35, 45, 135, 185);                          // 20261007 ZJH 复审 M-A：第二个节点的品种 1
        qv::StationDef st;                                                               // 20261007 ZJH 工位
        st.strName = QString::fromLatin1(kSt);
        st.strExecutor = QStringLiteral("local");                                        // 20261007 ZJH 本机执行（编辑器只编本机工位）
        // 20261007 ZJH 一个 BV 粗定位节点：顶层 = 品种 0 模板 0（导入口径），品种模板两份
        auto fnNode = [](const QString& strName, const QJsonObject& o0, const QJsonObject& o1) {
            qv::FlowNode node;                                                           // 20261007 ZJH 节点
            node.strName = strName;
            node.strType = bvRoughLocateType();
            const QVariantMap mTop = o0.toVariantMap();                                  // 20261007 ZJH 顶层 = 品种 0 模板 0
            for (auto it = mTop.cbegin(); it != mTop.cend(); ++it) node.params.set(it.key(), it.value());   // 20261007 ZJH 逐键铺顶层
            node.params.set(bvKeyProducts(), uiCompact(QJsonObject{{"0", o0}, {"1", o1}}));   // 20261007 ZJH 品种模板
            return node;                                                                 // 20261007 ZJH 交回
        };
        st.flow.nodes.push_back(fnNode(nodeName(), oP0, oP1));                           // 20261007 ZJH 节点 A（WS0）
        st.flow.nodes.push_back(fnNode(nodeB(), oB0, oB1));                              // 20261007 ZJH 复审 M-A：节点 B（WS1）
        sol.stations.push_back(st);
        // 20261007 ZJH 对位：BV 工位 WS0 的位置 0 目标 = 节点 A；WS1 的位置 0 目标 = 节点 B（两个引擎，忙不忙各管各的）
        qa::AlignWorkstationConfig ws;                                                   // 20261007 ZJH BV 工位
        ws.strName = QStringLiteral("WS0");
        ws.nPositionNum = 2;
        ws.comm.strChannel = QStringLiteral("plc");
        qa::AlignPositionConfig p0;                                                      // 20261007 ZJH 位置 0
        p0.nIndex = 0;
        p0.strStation = QString::fromLatin1(kSt);
        p0.target.strNode = nodeName();
        ws.vecPositions = {p0};
        qa::AlignWorkstationConfig ws1 = ws;                                             // 20261007 ZJH 复审 M-A：第二个 BV 工位
        ws1.strName = QStringLiteral("WS1");
        ws1.nBvIndex = ws.nBvIndex + 1;                                                  // 20261007 ZJH 序号不能重
        ws1.comm.nRegAddress = ws.comm.nRegAddress + 1000;                               // 20261007 ZJH 基址块错开
        ws1.vecPositions[0].target.strNode = nodeB();                                    // 20261007 ZJH 映射节点 B
        qa::AlignConfig cfg;                                                             // 20261007 ZJH align 段
        cfg.vecWorkstations.push_back(ws);
        cfg.vecWorkstations.push_back(ws1);
        sol.align = cfg.toJson();
        pStore = std::make_unique<qa::AlignDataStore>(qa::AlignDataStore::dirFor(strRoot + QStringLiteral("/align"), QStringLiteral("WS0")), ws.storeShape());   // 20261007 ZJH 运行数据
        if (!pStore->load(pErr) || !pStore->ensureProductCount(2, pErr) || !pStore->setCurrentIndex(0, pErr)) return false;   // 20261007 ZJH 两个品种、当前 0
        PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);          // 20261007 ZJH 工程师（有「改参数」）
        pEditor = std::make_unique<FlowEditController>(sol, registry, strRoot + QStringLiteral("/sol.json"));   // 20261007 ZJH 真编辑器
        qa::AlignDataStore* pRaw = pStore.get();                                         // 20261007 ZJH 钩子用
        hooks = quartz::app::makeBvTemplateHooks([pRaw](const QString& strWs) -> qa::AlignDataStore* {
            return strWs == QStringLiteral("WS0") ? pRaw : nullptr;                      // 20261007 ZJH 只有 WS0
        });
        // 20261007 ZJH 场景 m9 / 复审 M-A：两个 BV 工位的引擎忙不忙各由一个开关控制
        hooks.fnEngineBusy = [](const QString& strWs) { return strWs == QStringLiteral("WS1") ? g_bBusyWs1 : g_bEngineBusy; };
        pEditor->setBvTemplateHooks(hooks, &quartz::app::bvTransferActive, &quartz::app::bvTransferWorkImage);   // 20261007 ZJH 组合根钩子
        pEditor->openStation(QString::fromLatin1(kSt), nodeName());                      // 20261007 ZJH 切工位、选中节点（缓冲对齐）
        return true;                                                                     // 20261007 ZJH 成功
    }
    // 20261007 ZJH 节点（没有空指针）
    const qv::FlowNode* node(const QString& strNode) const {
        const qv::StationDef* pDef = sol.station(QString::fromLatin1(kSt));             // 20261007 ZJH 工位
        return pDef ? pDef->flow.node(strNode) : nullptr;                                // 20261007 ZJH 节点
    }
    // 20261007 ZJH 品种 k 模板 0 的原文（紧凑 JSON；没有空串）。复审：可指定节点（缺省节点 A）
    QString productText(int k, const QString& strNode = nodeName()) const {
        BvProductSets sets;                                                              // 20261007 ZJH 解析结果
        const qv::FlowNode* pNode = node(strNode);                                       // 20261007 ZJH 节点
        if (!pNode) return QString();                                                    // 20261007 ZJH 防御
        bvParseProducts(pNode->params.value(bvKeyProducts()).toString(), &sets, nullptr);   // 20261007 ZJH 解析
        return sets.contains(k) ? uiCompact(sets.value(k)) : QString();                  // 20261007 ZJH 原文
    }
    // 20261007 ZJH 复审：节点一个参数的原值（写过的；没写过空）
    QVariant param(const QString& strNode, const QString& strKey) const {
        const qv::FlowNode* pNode = node(strNode);                                       // 20261007 ZJH 节点
        return pNode ? pNode->params.value(strKey) : QVariant();                         // 20261007 ZJH 原值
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
    // 20261025 ZJH P2-b4c：带一句细节（失败时打出来）
    void check(bool bOk, const char* szWhat, const QString& strDetail) {
        if (!bOk) std::printf("  detail: %s\n", strDetail.toLocal8Bit().constData());   // 20261025 ZJH 细节先打
        check(bOk, szWhat);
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

// 20261021 ZJH Q17 评审 B-F1：工作区那条写口（setParamValue → LiveParamsCommand）同面板——BV 模板级键先过跨键闸、写了写回品种模板、撤销也写回
int scenarioQ17Workspace(UiRig& rig) {
    Verdict v;                                                                           // 20261021 ZJH 结论
    const QString strP0Before = rig.productText(0), strP1 = rig.productText(1);         // 20261021 ZJH 两个品种的原文
    QString strWhy;                                                                      // 20261021 ZJH 原因
    v.check(!rig.pEditor->setParamValue(nodeName(), QStringLiteral("trainAngleLow"), 20.0, &strWhy) && strWhy.contains(QStringLiteral("训练角")),
            "cross-key rule refuses through the workspace path");                          // 20261021 ZJH 下限 20 > 上限 5
    UiRig::pump(300);
    v.check(rig.productText(0) == strP0Before, "refused edit not mirrored");
    v.check(rig.pEditor->setParamValue(nodeName(), QStringLiteral("acceptScore"), 0.73, &strWhy), "valid edit written");
    UiRig::pump(400);                                                                    // 20261021 ZJH 写回排着的跑掉
    v.check(rig.productText(0).contains(QStringLiteral("0.73")), "valid edit mirrored into product 0");
    v.check(rig.productText(1) == strP1, "product 1 untouched");
    rig.pEditor->undoRedo(true);                                                         // 20261021 ZJH 撤销：旧值写回方案、也写回品种
    UiRig::pump(400);
    v.check(!rig.productText(0).contains(QStringLiteral("0.73")), "undo mirrored back into product 0");
    // 20261021 ZJH Q17 变异 E14（设计 D-h）：交出去之后条住工作区说明栏「BV 模板」页；这一页刚露出来时翻过去
    rig.pEditor->setPanelsDetached(true);                                                // 20261021 ZJH 同运行画面接管
    UiRig::pump(100);
    ToolWorkspace* pWsB = rig.pEditor->toolWorkspace();
    QWidget* pBvPage = pWsB ? pWsB->findChild<QWidget*>(QStringLiteral("wsBvPage")) : nullptr;
    auto* pSideTabs = pWsB ? pWsB->findChild<QTabWidget*>(QStringLiteral("wsSideTabs")) : nullptr;
    v.check(pBvPage && pSideTabs && pBvPage->isAncestorOf(rig.pEditor->bvTemplateBar()), "BV bar moved into the side panel page");
    if (pWsB && pBvPage && pSideTabs) {
        pWsB->setSidePageShown(pBvPage, false);                                          // 20261021 ZJH 先藏（模拟刚从非 BV 节点换过来）
        pSideTabs->setCurrentIndex(0);
        rig.pEditor->focusNode(QString::fromLatin1(kSt), nodeB());                       // 20261021 ZJH 换到另一个 BV 节点：条重摆、页露出来
        UiRig::pump(200);
        v.check(pWsB->sidePageShown(pBvPage) && pSideTabs->currentWidget() == pBvPage, "the BV page turns up and is brought to front");
    }
    return v.nFail == 0 ? 0 : 1;                                                         // 20261021 ZJH 0 = 全过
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

// 20261025 ZJH P2-b4c 场景 undo：BV 模板条的动作进撤销栈——改精定位、换目标、新建、右栏改按品种模板的键各一步，撤销缓冲与品种模板逐字节回去；
// 对位指令进行中改精定位：欠着写回时不让撤，写回到点并进那一步（撤一下两半一起回）；选中别的节点再选回（对齐写方案）不清栈
int scenarioUndo(UiRig& rig) {
    Verdict v;                                                                           // 20261025 ZJH 结论
    BvTemplateBar* pBar = rig.pEditor->bvTemplateBar();                                  // 20261025 ZJH 条
    auto* pSession = new UndoSession(rig.sol);                                           // 20261025 ZJH 故意不释放（_Exit）
    rig.pEditor->setUndoSession(pSession);
    QString strWhy;                                                                      // 20261025 ZJH 原因
    const auto fnSnap = [pSession] { return pSession->currentSnapshot(); };              // 20261025 ZJH 方案此刻
    const QByteArray ba0 = fnSnap();
    // 20261025 ZJH ① 改精定位一格：一步；撤销缓冲与品种 0 都回去
    v.check(pBar->editFineCell(QStringLiteral("lines[0].caliperNum"), QStringLiteral("23")), "cell found");
    UiRig::pump(300);
    v.check(pSession->stack()->index() == 1 && rig.productText(0).contains(QStringLiteral("\\\"caliperNum\\\":23")), "fine edit is one step and reaches product 0");
    const QByteArray ba1 = fnSnap();
    v.check(pSession->undo(&strWhy), "undo fine edit", strWhy);
    UiRig::pump(200);
    v.check(fnSnap() == ba0 && rig.productText(0) == uiCompact(rig.oP0), "undo: buffer and product 0 back byte for byte");
    v.check(pSession->redo(&strWhy), "redo fine edit", strWhy);
    UiRig::pump(200);
    v.check(fnSnap() == ba1, "redo: back to the edit");
    // 20261025 ZJH ② 对位指令进行中改精定位：欠着写回——撤销被拒；指令结束写回到点并进这一步；撤一下两半一起回
    g_bEngineBusy = true;
    v.check(pBar->editFineCell(QStringLiteral("lines[0].caliperNum"), QStringLiteral("29")), "cell found (busy)");
    UiRig::pump(300);
    const int nIdx2 = pSession->stack()->index();
    v.check(nIdx2 == 2 && rig.productText(0).contains(QStringLiteral("\\\"caliperNum\\\":23")), "busy: a step, product 0 not written yet");
    v.check(!pSession->undo(&strWhy) && strWhy.contains(QStringLiteral("写回")), "busy: undo refused while the write-back is owed", strWhy);
    g_bEngineBusy = false;
    UiRig::pump(500);
    v.check(rig.productText(0).contains(QStringLiteral("\\\"caliperNum\\\":29")), "idle: product 0 written");
    v.check(pSession->stack()->index() == nIdx2 && pSession->stack()->count() == nIdx2, "the late write-back merged into its step (no extra step)");
    v.check(pSession->undo(&strWhy), "undo the deferred edit", strWhy);
    UiRig::pump(200);
    v.check(fnSnap() == ba1, "undo: buffer and product 0 both back (both halves)");
    v.check(pSession->redo(&strWhy), "redo the deferred edit", strWhy);
    UiRig::pump(200);
    // 20261025 ZJH ③ 换目标到品种 2 · 模板 0：一步；撤销回到品种 1（记账、缓冲都回去）
    const QByteArray ba3 = fnSnap();
    pBar->chooseTarget(1, 0);
    UiRig::pump(200);
    v.check(rig.param(nodeName(), bvKeyEditSlot()).toString() == QStringLiteral("1/0") && pSession->stack()->index() == nIdx2 + 1, "target switch is one step");
    v.check(pSession->undo(&strWhy), "undo target switch", strWhy);
    UiRig::pump(200);
    v.check(fnSnap() == ba3 && rig.param(nodeName(), bvKeyEditSlot()).toString() == QStringLiteral("0/0"), "undo: edit target back to product 1, byte for byte");
    // 20261025 ZJH ④ 新建品种 1 的候补 1（拷当前）：一步；撤销品种模板逐字节回去
    emit pBar->createRequested(0, 1, true);
    UiRig::pump(200);
    v.check(pSession->stack()->index() == nIdx2 + 1 && fnSnap() != ba3, "create slot is one step");
    v.check(pSession->undo(&strWhy), "undo create slot", strWhy);
    UiRig::pump(200);
    v.check(fnSnap() == ba3, "undo create: byte for byte");
    // 20261025 ZJH ⑤ 右栏改按品种模板的键（面板写进缓冲后发提交）：一步，善后写回的品种模板一起撤
    PropertyPanel* pProps = rig.pEditor->findChild<PropertyPanel*>();
    v.check(pProps != nullptr, "property panel found");
    if (!pProps) return 1;
    QStringList lstFixes;   // 20261025 ZJH 钳位说明（不用）
    v.check(rig.sol.setParam(QString::fromLatin1(kSt), nodeName(), QStringLiteral("modelRoi"),
                             QVariantMap{{QStringLiteral("r1"), 52.0}, {QStringLiteral("c1"), 60.0}, {QStringLiteral("r2"), 150.0}, {QStringLiteral("c2"), 200.0}}, rig.registry, &strWhy, &lstFixes),
            "buffer modelRoi written", strWhy);
    emit pProps->paramCommitted(QStringLiteral("modelRoi"));
    UiRig::pump(200);
    v.check(pSession->stack()->index() == nIdx2 + 1 && rig.productText(0).contains(QStringLiteral("\"r1\":52")), "panel commit of a per-product template key is one step and reaches product 0");
    v.check(pSession->undo(&strWhy), "undo panel commit", strWhy);
    UiRig::pump(200);
    v.check(fnSnap() == ba3, "undo panel commit: buffer and product 0 back byte for byte");
    // 20261025 ZJH ⑥ 选中别的节点再选回（对齐会写记账）：不清栈，之前的步照样能撤
    const int nIdx6 = pSession->stack()->index();
    rig.pEditor->openStation(QString::fromLatin1(kSt), nodeB());
    UiRig::pump(200);
    rig.pEditor->openStation(QString::fromLatin1(kSt), nodeName());
    UiRig::pump(200);
    v.check(pSession->checkUntouched() && pSession->stack()->index() == nIdx6 && pSession->stack()->canUndo(), "selection sync does not clear the stack");
    // 20261025 ZJH ⑦ 清候补、删品种：各一步，撤销逐字节回去
    emit pBar->createRequested(0, 1, true);
    UiRig::pump(200);
    const QByteArray ba7 = fnSnap();
    emit pBar->clearSlotRequested(0, 1);
    UiRig::pump(200);
    v.check(fnSnap() != ba7 && pSession->undoText().contains(QStringLiteral("清掉")), "clear slot is one step", pSession->undoText());
    v.check(pSession->undo(&strWhy), "undo clear slot", strWhy);
    UiRig::pump(200);
    v.check(fnSnap() == ba7, "undo clear slot: byte for byte");
    emit pBar->removeProductRequested(1);
    UiRig::pump(200);
    v.check(fnSnap() != ba7 && pSession->undoText().contains(QStringLiteral("删除品种")), "remove product is one step", pSession->undoText());
    v.check(pSession->undo(&strWhy), "undo remove product", strWhy);
    UiRig::pump(200);
    v.check(fnSnap() == ba7, "undo remove product: byte for byte");
    // 20261025 ZJH ⑧ 对位指令进行中右栏改按品种模板的键：欠账并进那一步（写回到点之后撤一下两半一起回）
    g_bEngineBusy = true;
    v.check(rig.sol.setParam(QString::fromLatin1(kSt), nodeName(), QStringLiteral("modelRoi"),
                             QVariantMap{{QStringLiteral("r1"), 53.0}, {QStringLiteral("c1"), 60.0}, {QStringLiteral("r2"), 150.0}, {QStringLiteral("c2"), 200.0}}, rig.registry, &strWhy, &lstFixes),
            "buffer modelRoi written (busy)", strWhy);
    emit pProps->paramCommitted(QStringLiteral("modelRoi"));
    UiRig::pump(300);
    const int nIdx8 = pSession->stack()->index();
    g_bEngineBusy = false;
    UiRig::pump(500);
    v.check(rig.productText(0).contains(QStringLiteral("\"r1\":53")) && pSession->stack()->index() == nIdx8 && pSession->stack()->count() == nIdx8,
            "busy panel commit: the late write-back merged into its step");
    v.check(pSession->undo(&strWhy), "undo busy panel commit", strWhy);
    UiRig::pump(200);
    v.check(fnSnap() == ba7, "undo busy panel commit: both halves back");
    // 20261025 ZJH ⑨ 栈外写入之后条上的动作：先清栈（不吞进这一步），撤销只撤条上这一下
    v.check(rig.sol.setParam(QString::fromLatin1(kSt), nodeB(), QStringLiteral("modelRoi"),
                             QVariantMap{{QStringLiteral("r1"), 31.0}, {QStringLiteral("c1"), 40.0}, {QStringLiteral("r2"), 130.0}, {QStringLiteral("c2"), 180.0}}, rig.registry, &strWhy, &lstFixes),
            "outside write to node B", strWhy);
    const QByteArray baOut = fnSnap();
    pBar->chooseTarget(1, 0);
    UiRig::pump(200);
    v.check(pSession->stack()->index() == 1 && pSession->stack()->count() == 1, "an outside write before a bar action clears the stack first");
    v.check(pSession->undo(&strWhy), "undo the bar action after the outside write", strWhy);
    UiRig::pump(200);
    v.check(fnSnap() == baOut, "undo only the bar action (the outside write stays)");
    // 20261025 ZJH ⑩ 栈外写入之后选中节点（对齐会认下写入）：先核出来清栈，不被对齐的认下吞掉
    v.check(pSession->redo(&strWhy), "redo the bar action", strWhy);
    UiRig::pump(200);
    v.check(rig.sol.setParam(QString::fromLatin1(kSt), nodeB(), QStringLiteral("modelRoi"),
                             QVariantMap{{QStringLiteral("r1"), 32.0}, {QStringLiteral("c1"), 40.0}, {QStringLiteral("r2"), 130.0}, {QStringLiteral("c2"), 180.0}}, rig.registry, &strWhy, &lstFixes),
            "outside write to node B again", strWhy);
    rig.pEditor->openStation(QString::fromLatin1(kSt), nodeB());
    UiRig::pump(200);
    v.check(!pSession->checkUntouched(), "an outside write before a selection sync is not swallowed by the sync (the next check sees it)");
    v.check(!pSession->stack()->canUndo() && !pSession->stack()->canRedo(), "and the stack is cleared");
    // 20261025 ZJH ⑪ 对位忙时改精定位、等写回期间有栈外写入：到点先核出来清栈，写回另登记一步（只含写回，不把栈外那一下吞进 BV 那一步）
    rig.pEditor->openStation(QString::fromLatin1(kSt), nodeName());   // 20261025 ZJH 回到节点 A（⑩ 停在 B 上）
    UiRig::pump(200);
    g_bEngineBusy = true;
    v.check(pBar->editFineCell(QStringLiteral("lines[0].caliperNum"), QStringLiteral("31")), "cell found (busy, 11)");
    UiRig::pump(300);
    v.check(rig.sol.setParam(QString::fromLatin1(kSt), nodeB(), QStringLiteral("modelRoi"),
                             QVariantMap{{QStringLiteral("r1"), 33.0}, {QStringLiteral("c1"), 40.0}, {QStringLiteral("r2"), 130.0}, {QStringLiteral("c2"), 180.0}}, rig.registry, &strWhy, &lstFixes),
            "outside write while the write-back is owed", strWhy);
    g_bEngineBusy = false;
    UiRig::pump(500);
    v.check(rig.productText(1).contains(QStringLiteral("\\\"caliperNum\\\":31")), "idle: product 2 written (11; the target is product 2 since the redo in 10)");
    v.check(pSession->stack()->index() == 1 && pSession->undoText().contains(QStringLiteral("写回")), "the outside write cleared the stack; the write-back is its own step", pSession->undoText());
    return v.nFail == 0 ? 0 : 1;                                                         // 20261025 ZJH 0 = 全过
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

// ============================================================================
// 20261007 ZJH P2-5a 第二轮修正（复审）的场景
// ============================================================================

// 20261007 ZJH 一份模板 JSON → 节点参数集（逐键）
quartz::abi::ParamSet qabiParamsOf(const QJsonObject& o) {
    quartz::abi::ParamSet ps;                                                            // 20261007 ZJH 输出
    const QVariantMap m = o.toVariantMap();                                              // 20261007 ZJH 逐键
    for (auto it = m.cbegin(); it != m.cend(); ++it) ps.set(it.key(), it.value());       // 20261007 ZJH 放进去
    return ps;                                                                           // 20261007 ZJH 交回
}

// 20261007 ZJH 节点缓冲（顶层 fine 文本）里有没有这一段
bool flatFineHas(const UiRig& rig, const QString& strNode, const QString& strPiece) {
    return rig.param(strNode, bvKeyFine()).toString().contains(strPiece);               // 20261007 ZJH 缓冲的精定位文本
}

// 20261007 ZJH 复审 Minor 10：PLC 品种动作（FPEP / FPCP）在主线程的那一跳——与 main.cpp 的接法同一条路
//（修前 main.cpp 直接 applyAlignProductOp + 编辑区 refreshParams，用例照那个接法跑红；修后经编辑区的 runBvProductOp）
void applyProductOpLikeMain(UiRig& rig, const QString& strWs, int nOp, int nSrc, int nDst) {
    BvTemplateEditor ed(rig.sol, rig.registry);                                          // 20261007 ZJH 无状态的编辑器（状态在节点参数里）
    ed.setHooks(rig.hooks);                                                              // 20261007 ZJH 同编辑区那一套钩子
    quartz::app::AlignProductOpOutcome out;                                              // 20261007 ZJH 结果
    rig.pEditor->runBvProductOp(strWs, [&] { quartz::app::applyAlignProductOp(ed, rig.sol.align, strWs, nOp, nSrc, nDst, &out); });   // 20261007 ZJH 清 / 拷
}

// 20261007 ZJH 复审 M-A：A 推迟、B 当场写回之后 A 仍欠着；选回 A 不重载丢改动；指令结束 A 写进它自己的目标
int scenarioMaTwoNodes(UiRig& rig) {
    Verdict v;                                                                           // 20261007 ZJH 结论
    BvTemplateBar* pBar = rig.pEditor->bvTemplateBar();                                  // 20261007 ZJH 条
    const QString strSt = QString::fromLatin1(kSt);                                      // 20261007 ZJH 工位
    const QString strA0 = rig.productText(0);                                            // 20261007 ZJH A 品种 0 原文
    g_bEngineBusy = true;                                                                // 20261007 ZJH WS0 在执行指令（WS1 不忙）
    v.check(pBar->editFineCell(QStringLiteral("lines[0].caliperNum"), QStringLiteral("27")), "A cell found");   // 20261007 ZJH 改 A
    UiRig::pump(300);
    v.check(rig.productText(0) == strA0, "A deferred: product 0 not written yet");      // 20261007 ZJH 推迟
    rig.pEditor->openStation(strSt, nodeB());                                            // 20261007 ZJH 选 B
    UiRig::pump(200);
    v.check(pBar->editFineCell(QStringLiteral("lines[0].caliperNum"), QStringLiteral("33")), "B cell found");   // 20261007 ZJH 改 B
    UiRig::pump(300);
    v.check(rig.productText(0, nodeB()).contains(QStringLiteral("\\\"caliperNum\\\":33")), "B written at once (WS1 idle)");   // 20261007 ZJH B 当场写回
    v.check(rig.productText(0) == strA0, "A still owed after B wrote");                  // 20261007 ZJH A 没被顺手写、也没被清账
    rig.pEditor->openStation(strSt, nodeName());                                         // 20261007 ZJH 选回 A
    UiRig::pump(200);
    v.check(flatFineHas(rig, nodeName(), QStringLiteral("\"caliperNum\":27")), "A buffer kept its edit when selected again");   // 20261007 ZJH 没被 syncFlat 重载丢掉
    v.check(pBar->statusText().contains(QStringLiteral("对位指令进行中")), "A bar still says deferred");   // 20261007 ZJH 条上还说
    g_bEngineBusy = false;                                                               // 20261007 ZJH 指令结束
    UiRig::pump(500);
    v.check(rig.productText(0).contains(QStringLiteral("\\\"caliperNum\\\":27")), "A finally written into its own target");   // 20261007 ZJH 写进 A 的品种 0
    v.check(rig.productText(1) == uiCompact(rig.oP1), "A product 1 untouched");          // 20261007 ZJH 别的品种不动
    v.check(rig.productText(0, nodeB()).contains(QStringLiteral("\\\"caliperNum\\\":33")), "B keeps its write");   // 20261007 ZJH B 不受影响
    return v.nFail == 0 ? 0 : 1;                                                         // 20261007 ZJH 0 = 全过
}

// 20261007 ZJH 复审 M-A：推迟中关编辑器（程序退出那一路），引擎这时已经不忙——当场写回
int scenarioMaCloseIdle(UiRig& rig) {
    Verdict v;                                                                           // 20261007 ZJH 结论
    BvTemplateBar* pBar = rig.pEditor->bvTemplateBar();                                  // 20261007 ZJH 条
    const QString strA0 = rig.productText(0);                                            // 20261007 ZJH 原文
    g_bEngineBusy = true;                                                                // 20261007 ZJH 指令进行中
    v.check(pBar->editFineCell(QStringLiteral("lines[0].caliperNum"), QStringLiteral("27")), "cell found");
    UiRig::pump(300);
    v.check(rig.productText(0) == strA0, "deferred");                                    // 20261007 ZJH 推迟
    g_bEngineBusy = false;                                                               // 20261007 ZJH 指令刚结束、轮询还没看到（不跑事件）
    (void)rig.pEditor->requestClose();                                                   // 20261007 ZJH 关编辑器（程序退出）
    v.check(rig.productText(0).contains(QStringLiteral("\\\"caliperNum\\\":27")), "idle at close: written back");   // 20261007 ZJH 当场写回（原来欠账随退出丢掉）
    return v.nFail == 0 ? 0 : 1;                                                         // 20261007 ZJH 0 = 全过
}

// 20261007 ZJH 复审 M-A：推迟中关编辑器、引擎仍忙——不写，审计记一条「未写回」；之后指令结束也不再写（程序在退出）
int scenarioMaCloseBusy(UiRig& rig) {
    Verdict v;                                                                           // 20261007 ZJH 结论
    BvTemplateBar* pBar = rig.pEditor->bvTemplateBar();                                  // 20261007 ZJH 条
    const QString strA0 = rig.productText(0);                                            // 20261007 ZJH 原文
    g_bEngineBusy = true;                                                                // 20261007 ZJH 指令进行中
    v.check(pBar->editFineCell(QStringLiteral("lines[0].caliperNum"), QStringLiteral("27")), "cell found");
    UiRig::pump(300);
    (void)rig.pEditor->requestClose();                                                   // 20261007 ZJH 关编辑器（程序退出）
    v.check(rig.productText(0) == strA0, "busy at close: not written");                  // 20261007 ZJH 不在指令中途换模板
    const int nAudit = auditCount(QStringLiteral("未写回"), nodeName());                 // 20261007 ZJH 审计
    std::printf("audit lines about unwritten: %d\n", nAudit);
    v.check(nAudit >= 1, "busy at close: audit records the unwritten edit");             // 20261007 ZJH 原来什么都不记
    g_bEngineBusy = false;                                                               // 20261007 ZJH 指令结束
    UiRig::pump(400);
    v.check(rig.productText(0) == strA0, "after close: owed edit dropped, not written later");   // 20261007 ZJH 退出路上不再写
    return v.nFail == 0 ? 0 : 1;                                                         // 20261007 ZJH 0 = 全过
}

// 20261007 ZJH 复审 M-A：推迟中换型——欠账作废，不按同名节点写进新方案
int scenarioMaSwitch(UiRig& rig) {
    Verdict v;                                                                           // 20261007 ZJH 结论
    BvTemplateBar* pBar = rig.pEditor->bvTemplateBar();                                  // 20261007 ZJH 条
    g_bEngineBusy = true;                                                                // 20261007 ZJH 指令进行中
    v.check(pBar->editFineCell(QStringLiteral("lines[0].caliperNum"), QStringLiteral("27")), "cell found");
    UiRig::pump(300);
    // 20261007 ZJH 换型：同名节点换成新配方的内容（品种模板 N0 / N1，记账在品种 2 · 模板 0，缓冲 = N0——存盘时它正编辑品种 2 之前的状态）
    const QJsonObject oN0 = uiTpl(QStringLiteral("n0.png"), 20, 20, 120, 140);          // 20261007 ZJH 新配方品种 0
    const QJsonObject oN1 = uiTpl(QStringLiteral("n1.png"), 25, 25, 125, 145);          // 20261007 ZJH 新配方品种 1
    for (qv::FlowNode& n : rig.sol.stations[0].flow.nodes) {                             // 20261007 ZJH 找节点 A
        if (n.strName != nodeName()) continue;
        n.params = qabiParamsOf(oN0);                                                    // 20261007 ZJH 顶层 = N0
        n.params.set(bvKeyProducts(), uiCompact(QJsonObject{{"0", oN0}, {"1", oN1}}));   // 20261007 ZJH 新品种模板
        n.params.set(bvKeyEditSlot(), QStringLiteral("1/0"));                            // 20261007 ZJH 新配方记的账
    }
    (void)rig.pEditor->reloadStationForNewSolution(QString::fromLatin1(kSt));            // 20261007 ZJH 宿主按新方案重读
    UiRig::pump(100);
    g_bEngineBusy = false;                                                               // 20261007 ZJH 旧指令结束
    UiRig::pump(500);
    v.check(rig.productText(1) == uiCompact(oN1), "new recipe product 1 not overwritten by the old owed edit");   // 20261007 ZJH 原来：缓冲 N0 写进品种 2
    v.check(rig.productText(0) == uiCompact(oN0), "new recipe product 0 untouched");     // 20261007 ZJH 不动
    v.check(auditCount(QStringLiteral("未写回"), nodeName()) >= 1, "audit records the voided edit");   // 20261007 ZJH 作废也留痕
    return v.nFail == 0 ? 0 : 1;                                                         // 20261007 ZJH 0 = 全过
}

// 20261007 ZJH 复审 Minor 1：引擎忙（没有欠账）时结构性操作（换目标）一律拒绝并说明
int scenarioM1Structural(UiRig& rig) {
    Verdict v;                                                                           // 20261007 ZJH 结论
    BvTemplateBar* pBar = rig.pEditor->bvTemplateBar();                                  // 20261007 ZJH 条
    g_bEngineBusy = true;                                                                // 20261007 ZJH 指令进行中（没改过任何东西：没有欠账）
    pBar->chooseTarget(1, 0);                                                            // 20261007 ZJH 换到品种 2 · 模板 0
    UiRig::pump(200);
    v.check(rig.param(nodeName(), bvKeyEditSlot()).toString() == QStringLiteral("0/0"), "busy: edit target not switched");   // 20261007 ZJH 原来照换
    std::printf("status: %s\n", pBar->statusText().toLocal8Bit().constData());
    v.check(pBar->statusText().contains(QStringLiteral("请稍后")), "busy: bar says why");   // 20261007 ZJH 说原因
    g_bEngineBusy = false;                                                               // 20261007 ZJH 指令结束
    pBar->chooseTarget(1, 0);                                                            // 20261007 ZJH 再换
    UiRig::pump(200);
    v.check(rig.param(nodeName(), bvKeyEditSlot()).toString() == QStringLiteral("1/0"), "idle: switched");   // 20261007 ZJH 不忙照换
    return v.nFail == 0 ? 0 : 1;                                                         // 20261007 ZJH 0 = 全过
}

// 20261007 ZJH 复审 Minor 3：按品种节点没记账时，就地「训练」直接拦下并说先在条上选目标（训练图一个字不写）
int scenarioM3Unrecorded(UiRig& rig) {
    Verdict v;                                                                           // 20261007 ZJH 结论
    BvTemplateBar* pBar = rig.pEditor->bvTemplateBar();                                  // 20261007 ZJH 条
    QString strErr;                                                                      // 20261007 ZJH 原因
    QStringList lstFixes;                                                                // 20261007 ZJH 钳位说明（不用）
    v.check(rig.sol.setParam(QString::fromLatin1(kSt), nodeName(), bvKeyEditSlot(), QString(), rig.registry, &strErr, &lstFixes), "edit slot cleared");   // 20261007 ZJH 没记账
    rig.pEditor->refreshParams();                                                        // 20261007 ZJH 只刷新（不对齐）
    UiRig::pump(100);
    PropertyPanel* pProps = rig.pEditor->findChild<PropertyPanel*>();                    // 20261007 ZJH 属性面板
    v.check(pProps != nullptr, "property panel found");
    if (!pProps) return 1;                                                               // 20261007 ZJH 前提不成立
    emit pProps->buttonPressed(QStringLiteral("train"));                                 // 20261007 ZJH 等于用户点了「训练」
    UiRig::pump(300);
    std::printf("status: %s\n", pBar->statusText().toLocal8Bit().constData());
    v.check(pBar->statusText().contains(QStringLiteral("不动手")), "unrecorded: train blocked, bar says pick a target first");   // 20261007 ZJH 原来往下走
    v.check(rig.param(nodeName(), QStringLiteral("refImage")).toString() == QStringLiteral("a.png"), "unrecorded: refImage untouched");   // 20261007 ZJH 没写
    return v.nFail == 0 ? 0 : 1;                                                         // 20261007 ZJH 0 = 全过
}

// 20261007 ZJH 复审 Minor 10：推迟中来了 PLC 品种动作（FPCP 品种 1 → 2）——品种动作优先：欠账作废（不被提前写进品种 1 再拷走）、缓冲按品种模板重载、条上说
int scenarioP10ProductOp(UiRig& rig) {
    Verdict v;                                                                           // 20261007 ZJH 结论
    BvTemplateBar* pBar = rig.pEditor->bvTemplateBar();                                  // 20261007 ZJH 条
    const QString strA0 = rig.productText(0);                                            // 20261007 ZJH 品种 0 原文（已写回的那份）
    g_bEngineBusy = true;                                                                // 20261007 ZJH 指令进行中
    v.check(pBar->editFineCell(QStringLiteral("lines[0].caliperNum"), QStringLiteral("27")), "cell found");
    UiRig::pump(300);
    v.check(rig.productText(0) == strA0, "deferred");                                    // 20261007 ZJH 推迟
    applyProductOpLikeMain(rig, QStringLiteral("WS0"), 1, 0, 1);                         // 20261007 ZJH FPCP：品种 1 → 品种 2
    UiRig::pump(100);
    v.check(rig.productText(0) == strA0, "product op: owed edit not pushed into product 0");   // 20261007 ZJH 原来先写回再拷
    v.check(rig.productText(1) == strA0, "product op: product 1 = product 0's committed content");   // 20261007 ZJH 拷的是已写回的那份
    v.check(!flatFineHas(rig, nodeName(), QStringLiteral("\"caliperNum\":27")), "product op: buffer reloaded");   // 20261007 ZJH 缓冲重载
    std::printf("status: %s\n", pBar->statusText().toLocal8Bit().constData());
    v.check(pBar->statusText().contains(QStringLiteral("品种动作已改模板")), "product op: bar says the owed edit was voided");   // 20261007 ZJH 条上说
    v.check(auditCount(QStringLiteral("未写回"), nodeName()) >= 1, "product op: audit records the voided edit");   // 20261007 ZJH 审计
    g_bEngineBusy = false;                                                               // 20261007 ZJH 指令结束
    UiRig::pump(500);
    v.check(rig.productText(0) == strA0, "after command: voided edit not written");      // 20261007 ZJH 作废了就不再写
    return v.nFail == 0 ? 0 : 1;                                                         // 20261007 ZJH 0 = 全过
}

// 20261007 ZJH 复审 Minor 11：编辑器顶栏工位下拉按内容定最小宽度（先按短名摆过一次、之后导入出长名也跟上），超长名不撑屏
int scenarioM11StationWidth(UiRig& rig) {
    Verdict v;                                                                           // 20261007 ZJH 结论
    EditorToolBar* pTb = rig.pEditor->findChild<EditorToolBar*>();                       // 20261007 ZJH 编辑器顶栏
    QComboBox* pCombo = pTb ? pTb->findChild<QComboBox*>() : nullptr;                    // 20261007 ZJH 工位下拉
    v.check(pCombo != nullptr, "station combo found");
    if (!pCombo) return 1;                                                               // 20261007 ZJH 前提不成立
    (void)pCombo->minimumSizeHint();                                                     // 20261007 ZJH 按短名（S1）摆过一次（开机时的样子）
    (void)rig.pEditor->minimumSizeHint();
    const QString strLong = QStringLiteral("WS0-位置 0-目标相机");                       // 20261007 ZJH 导入生成的位置工位名
    qv::StationDef st2;                                                                  // 20261007 ZJH 新工位
    st2.strName = strLong;
    st2.strExecutor = QStringLiteral("local");
    rig.sol.stations.push_back(st2);
    rig.pEditor->refreshStationList();                                                   // 20261007 ZJH 导入之后宿主调
    UiRig::pump(100);
    const int nNeed = pCombo->fontMetrics().horizontalAdvance(strLong);                  // 20261007 ZJH 名字本身的宽
    const int nHave = std::max(pCombo->minimumWidth(), pCombo->minimumSizeHint().width());   // 20261007 ZJH 下拉至少有多宽
    std::printf("station name width %d, combo min width %d\n", nNeed, nHave);
    v.check(nHave >= nNeed, "combo wide enough for the long station name");              // 20261007 ZJH 原来停在「WS0-」
    // 20261007 ZJH 超长名：下拉省略（有上限）、整个编辑区不撑出逻辑屏宽
    qv::StationDef st3;                                                                  // 20261007 ZJH 超长名工位
    st3.strName = QString(200, QChar(0x5DE5));
    st3.strExecutor = QStringLiteral("local");
    rig.sol.stations.push_back(st3);
    rig.pEditor->refreshStationList();
    UiRig::pump(100);
    const int nCombo = std::max(pCombo->minimumWidth(), pCombo->minimumSizeHint().width());   // 20261007 ZJH 下拉最小宽
    const int nEditor = rig.pEditor->minimumSizeHint().width();                          // 20261007 ZJH 编辑区最小宽
    std::printf("combo min width with 200-char name %d, editor minimumSizeHint %d (screen 1707)\n", nCombo, nEditor);
    v.check(nCombo < 400, "combo min width capped");                                     // 20261007 ZJH 有上限
    v.check(nEditor < 1707, "editor min width < logical screen width 1707");             // 20261007 ZJH 不撑屏
    v.check(pCombo->itemData(pCombo->findText(st3.strName), Qt::ToolTipRole).toString() == st3.strName, "long name has a tooltip");   // 20261007 ZJH 悬停看全名
    return v.nFail == 0 ? 0 : 1;                                                         // 20261007 ZJH 0 = 全过
}

// 20261007 ZJH 场景表
using ScenarioFn = std::function<int(UiRig&)>;
const QHash<QString, ScenarioFn>& scenarios() {
    static const QHash<QString, ScenarioFn> s_map{                                       // 20261007 ZJH 只建一次
        {QStringLiteral("c2-bool"), scenarioC2},                                         // 20261007 ZJH C2
        {QStringLiteral("c1-empty-key"), scenarioC1},                                    // 20261007 ZJH C1
        {QStringLiteral("q17-ws"), scenarioQ17Workspace},                                // 20261021 ZJH Q17 评审 B-F1
        {QStringLiteral("m7-inplace"), scenarioM7},                                      // 20261007 ZJH m7
        {QStringLiteral("m9-busy"), scenarioM9},                                         // 20261007 ZJH m9
        {QStringLiteral("undo"), scenarioUndo},                                          // 20261025 ZJH P2-b4c：BV 模板条进撤销栈
        {QStringLiteral("m2-stations"), scenarioM2},                                     // 20261007 ZJH m2
        {QStringLiteral("m10-width"), scenarioM10},                                      // 20261007 ZJH m10
        {QStringLiteral("ma-two-nodes"), scenarioMaTwoNodes},                            // 20261007 ZJH 复审 M-A：两个节点各自欠账
        {QStringLiteral("ma-close-idle"), scenarioMaCloseIdle},                          // 20261007 ZJH 复审 M-A：关编辑器时不忙 → 写回
        {QStringLiteral("ma-close-busy"), scenarioMaCloseBusy},                          // 20261007 ZJH 复审 M-A：关编辑器时仍忙 → 审计未写回
        {QStringLiteral("ma-switch"), scenarioMaSwitch},                                 // 20261007 ZJH 复审 M-A：换型后欠账作废
        {QStringLiteral("m1-structural"), scenarioM1Structural},                         // 20261007 ZJH 复审 Minor 1：引擎忙拒结构性操作
        {QStringLiteral("m3-unrecorded"), scenarioM3Unrecorded},                         // 20261007 ZJH 复审 Minor 3：没记账拦就地编辑
        {QStringLiteral("p10-productop"), scenarioP10ProductOp},                         // 20261007 ZJH 复审 Minor 10：品种动作作废欠账
        {QStringLiteral("m11-station-width"), scenarioM11StationWidth}};                 // 20261007 ZJH 复审 Minor 11：工位下拉宽度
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

TEST_CASE("Q17 review B-F1: the workspace write path checks BV cross-key rules, mirrors template keys into the product template, and undo mirrors back") {
    QString strOut;                                                                      // 20261021 ZJH 子进程输出
    const int nRc = runUiChildProcess(QStringLiteral("q17-ws"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS q17-ws")));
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

TEST_CASE("P2-b4c BV template bar undo: a fine edit, a target switch, a new slot and a panel commit of a per-product key are one step each and undo buffer and product template byte for byte; a deferred write-back blocks undo until it lands and then merges into its step; selection sync does not clear the stack") {
    QString strOut;                                                                      // 20261025 ZJH 子进程输出
    const int nRc = runUiChildProcess(QStringLiteral("undo"), &strOut);                  // 20261025 ZJH 起子进程
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS undo")));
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

// ---- 20261007 ZJH P2-5a 第二轮修正（复审）----

// 20261007 ZJH 一个场景跑一遍、核退出码与总结论
void checkUiScenario(const char* szScenario) {
    QString strOut;                                                                      // 20261007 ZJH 子进程输出
    const int nRc = runUiChildProcess(QString::fromLatin1(szScenario), &strOut);         // 20261007 ZJH 起子进程
    INFO(strOut.toStdString());
    CHECK(nRc == 0);                                                                     // 20261007 ZJH 正常退出且全过
    CHECK(strOut.contains(QStringLiteral("PASS %1").arg(QString::fromLatin1(szScenario))));
}

TEST_CASE("P2-5a 复审 M-A 推迟写回按（工位, 节点）各记一笔：A 推迟、B 当场写回之后 A 仍欠着，选回 A 不被重载丢改动，指令结束 A 写进它自己的目标") {
    checkUiScenario("ma-two-nodes");
}

TEST_CASE("P2-5a 复审 M-A 推迟中关编辑器（程序退出）：引擎已不忙就当场写回") {
    checkUiScenario("ma-close-idle");
}

TEST_CASE("P2-5a 复审 M-A 推迟中关编辑器（程序退出）：引擎仍忙不写，审计记一条「未写回」，之后也不再写") {
    checkUiScenario("ma-close-busy");
}

TEST_CASE("P2-5a 复审 M-A 推迟中换型：欠账作废，不按同名节点写进新方案，审计留痕") {
    checkUiScenario("ma-switch");
}

TEST_CASE("P2-5a 复审 Minor 1 对位指令进行中（没有欠账也算）换品种 / 槽一律拒绝并说「请稍后」，指令结束照换") {
    checkUiScenario("m1-structural");
}

TEST_CASE("P2-5a 复审 Minor 3 按品种节点没记账时就地「训练」直接拦下、条上说先选目标，训练图不写") {
    checkUiScenario("m3-unrecorded");
}

TEST_CASE("P2-5a 复审 Minor 10 推迟中来了 PLC 品种动作（FPCP）：品种动作优先，未写回的改动作废（不被提前写回再拷走）、缓冲重载、条上与审计说明") {
    checkUiScenario("p10-productop");
}

TEST_CASE("P2-5a 复审 Minor 11 编辑器顶栏工位下拉按内容定宽（导入出长名后跟上）、超长名有上限带悬停提示、编辑区不撑屏") {
    checkUiScenario("m11-station-width");
}
