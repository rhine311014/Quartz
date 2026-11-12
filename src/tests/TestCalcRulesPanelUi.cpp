// 20261111 ZJH S1（节点设置窗口整窗退役，第一段）：计算（Calc）工具的规则表搬进主界面工作区的界面用例。
// 同 TestToolFlowUi 的做法：本测试进程只有 QCoreApplication，界面在子进程里跑（自己这个 exe 带 --calcrules-ui-child <场景> <根目录>，
// TestMain 拦下、不进 doctest）；子进程 offscreen、设置与日志一律写临时根目录、工程师登录、uiChildFinish 直接终止本进程收尾；父进程只看退出码与输出。
// 新开文件而不是塞进 TestToolFlowUi：那个文件另有会话在改，分开免得冲突。
//
// 场景：
//   calcrules  选中计算工具规则表露出（内容 = 方案里的规则）、别的工具藏；改一格写回一步可撤销；写错一行不写回、改对了才写；「插入字段…」；
//              试算栏读试跑的检查项；原文模式写回 / 坏原文不写回；外部改 rules（含限值总表走的改限、撤销 / 重做）表跟上；有没写对的行 / 原文模式时无关刷新不冲掉输入
//   calcplaces 计算节点能出现的每一种场合都看得到规则表：检测排法、旧样子、对位的位置工位；装配主干（结构锁着）与群组里的计算节点不出规则表；工作区没有「更多设置…」入口（节点设置窗口 S5 撤了）
//   calcauto   （评审 I1）「改了就跑」开着：选中计算工具改规则自动重跑、撤销后补跑，试算栏不把旧判定当现在的；离开后预览条还回、不白跑
//   calcswitch （评审 I2、建议 4）规则面板里编辑器开着换选中（另一个计算 / 非计算 / 前序卡片双击 / 表达式框）：提交到旧节点、不写错、卡片不重复；有没写对的行离开时提示
//   calcreject （评审 I3、建议 2、建议 8）写回被拒（没权限 / 参数锁定 / 引用闸 + 仍然写入 / 生产态）：方案与撤销栈不动、待写行与原因留着；只读态
//   calcuser   （评审 缺口 4、5、6）真实用户路径各一步撤销、改名 / 删除 / 换工位、真实选字段弹框的候选
#include <doctest/doctest.h>

#include "AppMode.h"             // 20261111 ZJH 调机 / 生产态（规则表只读态）
#include "AppSettings.h"         // 20261111 ZJH 改参不自动重跑（注入的试跑结果不被真跑冲掉）
#include "HalconView.h"          // 20261111 ZJH 场景 calcauto：离屏内存窗口（同钉图用例）
#include <HalconCpp.h>            // 20261111 ZJH 场景 calcauto：造一张图落盘
#include "AsmCreate.h"           // 20261111 ZJH 场景 calcplaces：建一个对位工位（有位置工位）
#include "AsmTrunk.h"            // 20261111 ZJH 场景 calcplaces：位置工位名
#include "BuiltinTools.h"        // 20261111 ZJH 内置流程工具（与组合根同口径）
#include "CalcRulesTable.h"      // 20261111 ZJH 规则行的纯逻辑：用例读 / 比规则、造限值改写
#include "CheckItem.h"           // 20261111 ZJH 试算栏读的检查项（abi::CheckItem、kFieldItems）
#include "EditorToolBar.h"       // 20261111 ZJH 顶栏：点一次「试跑一帧」对上世代号
#include "FieldPicker.h"         // 20261111 ZJH 候选字段（FieldCand）
#include "FlowCanvas.h"          // 20261111 ZJH 场景 calcuser：画布改名（renameNodeInteractive）
#include "FlowCanvasModel.h"     // 20261111 ZJH 草稿的撤销栈
#include "FlowEditController.h"  // 20261111 ZJH 被测：编辑器
#include "FlowGroups.h"          // 20261111 ZJH 群组：groupOf
#include "Logger.h"              // 20261111 ZJH 子进程日志写临时目录
#include "Paths.h"               // 20261111 ZJH 子进程根目录
#include "PermGuard.h"           // 20261111 ZJH 工程师登录
#include "PluginHost.h"          // 20261111 ZJH 插件注册表
#include "PreviewStrip.h"        // 20261111 ZJH 预览条：当图像部件交给工作区，看它让位
#include "RulesPage.h"           // 20261111 ZJH 被测：规则表
#include "Solution.h"            // 20261111 ZJH 内存方案
#include "Theme.h"               // 20261111 ZJH 截图要套上全局样式表
#include "ToolFlowView.h"        // 20261111 ZJH 工具流程视图：点工具、编组
#include "ToolRegistry.h"        // 20261111 ZJH 注册表
#include "ToolWorkspace.h"       // 20261111 ZJH 被测：工作区

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QAbstractButton>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QTableWidget>
#include <QUndoStack>
#include <cstdio>
#include <cstdlib>
#include <memory>

#ifdef _WIN32
#include <crtdbg.h>    // 20261111 ZJH Debug CRT 的报告方式（断言不弹框）
#include <windows.h>   // 20261111 ZJH SetErrorMode：崩溃不弹 WER 对话框
#endif
#include "UiChildSupport.h"   // 20261111 ZJH 子进程收尾与父进程两段等待

using namespace quartz::ui;
namespace qv = quartz::vision;

namespace {

constexpr const char* kSt = "S1";   // 20261111 ZJH 工位名（ASCII：命令行与日志里好认）
int g_nFails = 0;                   // 20261111 ZJH 本场景失败条数

// 20261111 ZJH 断言：不过就打一行 FAIL 并计数（不中断场景，后面的照样跑）
void expect(bool bOk, const char* szWhat, const QString& strDetail = QString()) {
    if (bOk) return;                                                      // 20261111 ZJH 过了不说话
    ++g_nFails;                                                           // 20261111 ZJH 失败数 +1
    std::printf("FAIL %s %s\n", szWhat, qPrintable(strDetail));          // 20261111 ZJH 打一行，父进程认
    std::fflush(stdout);                                                  // 20261111 ZJH 冲进管道
}

// 20261111 ZJH 处理事件若干毫秒（0 ms 同步计时器、排队的信号）
void pump(int nMs) {
    QElapsedTimer timer;  // 20261111 ZJH 计时
    timer.start();        // 20261111 ZJH 开始
    while (timer.elapsed() < nMs) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);   // 20261111 ZJH 转事件循环
}

// 20261111 ZJH 造一个节点
qv::FlowNode mk(const QString& strName, const QString& strType) {
    qv::FlowNode n;          // 20261111 ZJH 新节点
    n.strName = strName;     // 20261111 ZJH 名字
    n.strType = strType;     // 20261111 ZJH 类型
    return n;                // 20261111 ZJH 交回
}

const QString kCalc = QStringLiteral("计算");   // 20261111 ZJH 计算节点的名字

// 20261111 ZJH 起始规则：两条（一条引用卡尺、带上下限；一条常数、带单位）
QString rules0() {
    return QString::fromUtf8(R"JSON([{"name":"两倍","expr":"{卡尺.value} * 2","min":1,"max":100},{"name":"常数","expr":"1 + 1","unit":"mm"}])JSON");
}

// 20261111 ZJH 子进程的被测环境：注册表、方案、编辑器
struct CalcRig {
    qv::ToolRegistry registry;                     // 20261111 ZJH 插件注册表
    qv::Solution sol;                              // 20261111 ZJH 内存方案
    std::unique_ptr<FlowEditController> pEditor;   // 20261111 ZJH 编辑器（堆上：收尾不析构）
    QString strStation;                            // 20261111 ZJH 打开的工位

    // 20261111 ZJH fnBuild 往方案里放工位；返回要打开的工位名（空 = 缺省的检测工位 S1）
    bool setUp(const QString& strRoot, const std::function<QString(qv::Solution&)>& fnBuild = {}) {
        qv::PluginHost host;   // 20261111 ZJH 插件宿主
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);   // 20261111 ZJH 真插件
        QString strBuiltinErr;   // 20261111 ZJH 内置工具注册的失败原因
        qv::registerBuiltinFlowTools(registry, &strBuiltinErr);   // 20261111 ZJH 内置流程工具（与组合根同口径）
        QString strOpen = fnBuild ? fnBuild(sol) : QString();   // 20261111 ZJH 场景自己搭方案
        if (strOpen.isEmpty()) {   // 20261111 ZJH 缺省：图像源 → {形状匹配, 卡尺 → 计算}
            qv::StationDef st;   // 20261111 ZJH 检测工位
            st.strName = QString::fromLatin1(kSt);
            st.strExecutor = QStringLiteral("local");   // 20261111 ZJH 本机执行
            st.flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"))
                          << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper")) << mk(kCalc, QStringLiteral("Calc"));
            st.flow.nodes[3].params.set(QStringLiteral("rules"), rules0());   // 20261111 ZJH 计算的规则
            st.flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("形状匹配")};
            st.flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺")};
            st.flow.edges << qv::FlowEdge{QStringLiteral("卡尺"), kCalc};
            sol.stations.push_back(st);   // 20261111 ZJH 进方案
            strOpen = QString::fromLatin1(kSt);   // 20261111 ZJH 打开它
        }
        strStation = strOpen;   // 20261111 ZJH 记下
        PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261111 ZJH 工程师（改参数）
        AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261111 ZJH 调机态（规则表在生产态是只读的；评审建议 2）
        pEditor = std::make_unique<FlowEditController>(sol, registry, strRoot + QStringLiteral("/sol.json"));
        pEditor->openStation(strOpen);   // 20261111 ZJH 载工位
        pump(50);
        return pEditor->currentStation() == strOpen;   // 20261111 ZJH 载上了
    }
    // 20261111 ZJH 方案里某工位某节点某参数（没有 = 占位串）
    QString liveParam(const QString& strSt, const QString& strNode, const QString& strKey) const {
        const qv::StationDef* pDef = sol.station(strSt);                          // 20261111 ZJH 工位
        const qv::FlowNode* p = pDef ? pDef->flow.node(strNode) : nullptr;        // 20261111 ZJH 节点
        return p ? p->params.value(strKey).toString() : QStringLiteral("<no node>");
    }
    QString rules() const { return liveParam(strStation, kCalc, QStringLiteral("rules")); }   // 20261111 ZJH 计算节点的规则原文
};

// 20261111 ZJH 规则原文规整成表格转出来的样子（比「内容相等」用，不比排版）
QString norm(const QString& strJson) {
    QVector<RuleRow> vecRows;   // 20261111 ZJH 拆出的行
    QString strErr;             // 20261111 ZJH 拆不开的原因
    if (!rowsFromJson(strJson, &vecRows, &strErr)) return QStringLiteral("<bad: ") + strErr + QStringLiteral(">");
    return rowsToJson(vecRows);   // 20261111 ZJH 规整后的原文
}

// 20261111 ZJH 规则表里的表格
QTableWidget* tableOf(RulesPage* pPage) { return pPage ? pPage->findChild<QTableWidget*>() : nullptr; }

// 20261111 ZJH 表格某格的字（没有这格 = 占位串）
QString cell(QTableWidget* pTable, int nRow, int nCol) {
    const QTableWidgetItem* pItem = pTable ? pTable->item(nRow, nCol) : nullptr;   // 20261111 ZJH 那一格
    return pItem ? pItem->text() : QStringLiteral("<none>");
}

// 20261111 ZJH 取表格某格；取不到（行 / 列越界、表被重摆后没有这格）就记一次用例失败并返回空——调用方判空，不许崩
QTableWidgetItem* itemAt(QTableWidget* pTable, int nRow, int nCol, const char* szWhat) {
    QTableWidgetItem* pItem = pTable ? pTable->item(nRow, nCol) : nullptr;   // 20261111 ZJH 那一格
    if (!pItem) expect(false, szWhat, QStringLiteral("no cell at %1,%2").arg(nRow).arg(nCol));   // 20261111 ZJH 取不到：失败一次
    return pItem;   // 20261111 ZJH 可能为空
}

// 20261111 ZJH 改表格某格的字（触发 itemChanged = 与人在格里改完回车同一条路）；取不到格返回假
bool setCell(QTableWidget* pTable, int nRow, int nCol, const QString& strText) {
    QTableWidgetItem* pItem = itemAt(pTable, nRow, nCol, "cell to edit exists");   // 20261111 ZJH 要改的格
    if (!pItem) return false;       // 20261111 ZJH 取不到：失败已记
    pItem->setText(strText);        // 20261111 ZJH 改字
    return true;                    // 20261111 ZJH 改了
}

// 20261111 ZJH 页里按字找按钮
QPushButton* buttonOf(QWidget* pParent, const QString& strText) {
    for (QPushButton* pBtn : pParent->findChildren<QPushButton*>()) {   // 20261111 ZJH 逐个按钮
        if (pBtn->text() == strText) return pBtn;                        // 20261111 ZJH 字对上
    }
    return nullptr;   // 20261111 ZJH 没有
}

// 20261111 ZJH 把工作区做成可见的顶层窗口（露着才有真实布局）
QWidget* showWorkspace(FlowEditController* pEd, int nW, int nH) {
    QWidget* pWsW = pEd->workspaceWidget();   // 20261111 ZJH 工作区
    pWsW->setParent(nullptr);                 // 20261111 ZJH 摘出来当顶层窗口
    pWsW->resize(nW, nH);                     // 20261111 ZJH 给尺寸
    pWsW->show();                             // 20261111 ZJH 露
    pump(100);                                // 20261111 ZJH 让布局摆一遍
    return pWsW;                              // 20261111 ZJH 交回
}

// 20261111 ZJH 点一次「试跑一帧」对上世代号（没帧的试跑当场报「要一帧」、什么都不跑；编辑器只认世代号对得上的结果，见 TestToolFlowUi 的 touch 场景）
void primeTrialEpoch(FlowEditController* pEd, LocalFlowRunner* pRunner) {
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());   // 20261111 ZJH 顶栏
    if (!pBar || !pRunner) return;                                      // 20261111 ZJH 没有就不点
    QSignalSpy spyRun(pRunner, &LocalFlowRunner::finished);            // 20261111 ZJH 等试跑回来
    emit pBar->trialRunClicked();                                       // 20261111 ZJH 点
    for (int i = 0; i < 100 && spyRun.isEmpty(); ++i) pump(50);         // 20261111 ZJH 最多等 5 s
}

// 20261111 ZJH 造一条检查项（规则名、值、合不合格）
quartz::abi::CheckItem checkItemOf(const QString& strName, double dValue, bool bOk) {
    quartz::abi::CheckItem checkItem;   // 20261111 ZJH 一条检查项
    checkItem.strName = strName;        // 20261111 ZJH 规则名
    checkItem.dValue = dValue;          // 20261111 ZJH 值
    checkItem.bOk = bOk;                // 20261111 ZJH 合不合格
    return checkItem;                   // 20261111 ZJH 交回
}

// 20261111 ZJH 经执行器的 finished 注入一轮试跑结果：指定节点名的检查项（改名后用新名）
void injectCalcItemsNamed(LocalFlowRunner* pRunner, const QString& strNode, const QVector<quartz::abi::CheckItem>& vecItems) {
    quartz::ui::LocalRunResult runResult;   // 20261111 ZJH 一轮结果
    runResult.bOk = true;
    runResult.view.strStation = QString::fromLatin1(kSt);
    runResult.view.nRunSeq = 2;
    runResult.view.bOk = true;
    runResult.view.bHasFrame = true;
    runResult.view.pDisplay = std::make_shared<qv::DisplayPack>();   // 20261111 ZJH 显示包不能空
    runResult.scalars.insert(strNode + QLatin1Char('.') + QLatin1String(quartz::abi::kFieldItems), quartz::abi::checkItemsToList(vecItems));
    emit pRunner->finished(runResult);   // 20261111 ZJH 注入
}

// 20261111 ZJH 经执行器的 finished 注入一轮试跑结果：计算节点的检查项（名字、值、合不合格、单位）
void injectCalcItems(LocalFlowRunner* pRunner, const QVector<quartz::abi::CheckItem>& vecItems) {
    quartz::ui::LocalRunResult runResult;   // 20261111 ZJH 一轮结果
    runResult.bOk = true;
    runResult.view.strStation = QString::fromLatin1(kSt);
    runResult.view.nRunSeq = 2;
    runResult.view.bOk = true;
    runResult.view.bHasFrame = true;
    runResult.view.pDisplay = std::make_shared<qv::DisplayPack>();   // 20261111 ZJH 显示包不能空
    runResult.scalars.insert(kCalc + QLatin1Char('.') + QLatin1String(quartz::abi::kFieldItems), quartz::abi::checkItemsToList(vecItems));   // 20261111 ZJH 计算.items
    emit pRunner->finished(runResult);   // 20261111 ZJH 注入
}

// ============================================================================
// 场景 calcrules
// ============================================================================
int scenarioCalcRules(const QString& strRoot) {
    auto* pRig = new CalcRig();   // 20261111 ZJH 故意不释放（收尾直接终止）
    expect(pRig->setUp(strRoot), "rig set up");
    Theme::instance().apply(ThemeKind::Light);   // 20261111 ZJH 套上全局样式表（截图与字色规则）
    FlowEditController* pEd = pRig->pEditor.get();   // 20261111 ZJH 编辑器
    ToolWorkspace* pWs = pEd->toolWorkspace();       // 20261111 ZJH 工作区
    RulesPage* pPage = pEd->rulesPage();             // 20261111 ZJH 规则表
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261111 ZJH 预览条
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();                // 20261111 ZJH 试跑结果从它的 finished 注入
    expect(pWs && pPage && pStrip && pRunner, "workspace, rules page, preview strip and runner found");
    if (!pWs || !pPage || !pStrip || !pRunner) return 1;
    AppSettings::setAutoRunOnChange(false);   // 20261111 ZJH 改参不自动重跑（真跑一轮会换掉注入的试跑结果；设置写在临时目录）
    QWidget* pWsW = showWorkspace(pEd, 1200, 420);   // 20261111 ZJH 工作区露着
    pWs->setImageWidget(pStrip);   // 20261111 ZJH 同宿主：预览条交给工作区（看它给规则表让位）
    pWs->setFieldLayout(true);     // 20261111 ZJH 检测排法（主界面调机态就是它）
    pump(100);
    primeTrialEpoch(pEd, pRunner);   // 20261111 ZJH 对上试跑世代号
    const QUndoStack* pStack = pEd->draftModel().undoStack();   // 20261111 ZJH 撤销栈（数「多一步」）
    QString strWhy;   // 20261111 ZJH 失败原因
    const QString strCalc0 = rules0();   // 20261111 ZJH 方案里起始的规则原文

    // ---- a. 选中计算：规则表露出、内容 = 方案里的规则；选别的工具：藏；图像源的专用卡片行为不变 ----
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));
    pump(100);
    expect(!pWs->typePanelShown(QStringLiteral("Calc")) && !pStrip->isHidden(), "a: another tool (caliper): no rules panel, the preview stays");
    const QSize szMinCaliper = pWsW->minimumSizeHint();   // 20261111 ZJH 选着卡尺时工作区的最小尺寸
    pEd->focusNode(QString::fromLatin1(kSt), kCalc);
    pump(100);
    const QSize szMinCalc = pWsW->minimumSizeHint();      // 20261111 ZJH 选着计算时工作区的最小尺寸
    std::printf("info min size caliper=%dx%d calc=%dx%d\n", szMinCaliper.width(), szMinCaliper.height(), szMinCalc.width(), szMinCalc.height());
    expect(szMinCalc.height() <= szMinCaliper.height() && szMinCalc.width() <= szMinCaliper.width(), "a: the rules panel does not raise the workspace's minimum size above a caliper's");
    QTableWidget* pT = tableOf(pPage);   // 20261111 ZJH 表格
    expect(pT != nullptr, "rules table found");
    if (!pT) return 1;
    expect(pWs->typePanelShown(QStringLiteral("Calc")) && pStrip->isHidden(), "a: a calc tool: the rules panel shows in the image slot, the preview steps aside");
    expect(pT->rowCount() == 2 && cell(pT, 0, kRuleColName) == QStringLiteral("两倍") && cell(pT, 0, kRuleColExpr) == QStringLiteral("{卡尺.value} * 2")
               && cell(pT, 0, kRuleColMin) == QStringLiteral("1") && cell(pT, 0, kRuleColMax) == QStringLiteral("100")
               && cell(pT, 1, kRuleColName) == QStringLiteral("常数") && cell(pT, 1, kRuleColUnit) == QStringLiteral("mm"),
           "a: the table holds the rules in the solution", QString::number(pT->rowCount()));
    expect(norm(pPage->currentJson()) == norm(pRig->rules()), "a: the page's rules equal the solution's");
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("图像源"));
    pump(100);
    expect(!pWs->typePanelShown(QStringLiteral("Calc")) && pWs->typeCardsShown() && !pStrip->isHidden(), "a: the image source keeps its own cards, the rules panel hides, the preview is back");
    pEd->focusNode(QString::fromLatin1(kSt), kCalc);
    pump(100);
    expect(pWs->typePanelShown(QStringLiteral("Calc")) && !pWs->typeCardsShown(), "a: back on the calc tool: the rules panel again, no source cards");

    // ---- b. 改一格（写对）→ 方案变、撤销栈多一步；撤销 → 方案与表都回去；重做 → 都回来 ----
    const int nIdx0 = pStack->index();   // 20261111 ZJH 改之前撤销栈的位置
    setCell(pT, 0, kRuleColMin, QStringLiteral("2"));   // 20261111 ZJH 下限 1 → 2
    pump(100);
    QVector<RuleRow> vecRows;   // 20261111 ZJH 方案里规则拆出的行
    QString strErr;             // 20261111 ZJH 拆不开的原因
    expect(rowsFromJson(pRig->rules(), &vecRows, &strErr) && vecRows.size() == 2 && vecRows[0].strMin == QStringLiteral("2"), "b: one cell edit writes the solution", pRig->rules());
    expect(pStack->index() == nIdx0 + 1, "b: the undo stack grew by exactly one step", QStringLiteral("%1 -> %2").arg(nIdx0).arg(pStack->index()));
    expect(!pPage->hasPending() && cell(pT, 0, kRuleColMin) == QStringLiteral("2"), "b: nothing pending, the table shows the new value");
    const QString strCalc1 = pRig->rules();   // 20261111 ZJH 改后的规则原文
    pEd->undoRedo(true);   // 20261111 ZJH 撤销
    pump(100);
    pT = tableOf(pPage);   // 20261111 ZJH 重取（表被重摆过，旧指针可能悬空）
    expect(pRig->rules() == strCalc0 && pStack->index() == nIdx0, "b: undo puts the solution back", pRig->rules());
    expect(cell(pT, 0, kRuleColMin) == QStringLiteral("1"), "b: undo puts the table back", cell(pT, 0, kRuleColMin));
    pEd->undoRedo(false);  // 20261111 ZJH 重做
    pump(100);
    pT = tableOf(pPage);
    expect(pRig->rules() == strCalc1, "b: redo brings the solution back", pRig->rules());
    expect(cell(pT, 0, kRuleColMin) == QStringLiteral("2"), "b: redo brings the table back", cell(pT, 0, kRuleColMin));

    // ---- c. 写错一行（语法错）→ 方案不变、该行标出错误；改对后才写回 ----
    const int nIdx1 = pStack->index();   // 20261111 ZJH 改之前撤销栈的位置
    pT->setCurrentCell(1, kRuleColName);   // 20261111 ZJH 选中第二行
    setCell(pT, 1, kRuleColExpr, QStringLiteral("1 + "));   // 20261111 ZJH 写成残缺的表达式
    pump(100);
    expect(pRig->rules() == strCalc1 && pStack->index() == nIdx1, "c: a syntax error writes nothing", pRig->rules());
    expect(pPage->hasPending(), "c: the page knows a change is pending");
    const QTableWidgetItem* pBadCell = itemAt(pT, 1, kRuleColExpr, "c: the bad cell exists");   // 20261111 ZJH 写错的那一格（取不到 = 用例失败，不崩）
    expect(pBadCell && pBadCell->background().style() != Qt::NoBrush && !pBadCell->toolTip().isEmpty(), "c: the bad cell is marked and says why", pBadCell ? pBadCell->toolTip() : QString());
    setCell(pT, 1, kRuleColExpr, QStringLiteral("1 + 3"));   // 20261111 ZJH 改对
    pump(100);
    vecRows.clear();
    expect(rowsFromJson(pRig->rules(), &vecRows, &strErr) && vecRows.size() == 2 && vecRows[1].strExpr == QStringLiteral("1 + 3"), "c: fixed, then it is written", pRig->rules());
    expect(!pPage->hasPending() && pStack->index() == nIdx1 + 1, "c: nothing pending and one step more on the stack (the bad edit left no step)", QString::number(pStack->index() - nIdx1));
    const QTableWidgetItem* pFixedCell = itemAt(pT, 1, kRuleColExpr, "c: the fixed cell exists");   // 20261111 ZJH 改对后的那一格
    expect(pFixedCell && pFixedCell->background().style() == Qt::NoBrush, "c: the mark is gone");

    // ---- d. 「插入字段…」：候选与窗口同一口径；经注入的选择把引用插进表达式并写回 ----
    bool bCaliperValue = false;   // 20261111 ZJH 候选里有卡尺.value
    for (const FieldCand& c : pEd->rulesPickCandidates()) bCaliperValue = bCaliperValue || (c.strNode == QStringLiteral("卡尺") && c.strField == QStringLiteral("value"));
    expect(bCaliperValue, "d: the candidates list the upstream caliper value");
    bool bAllUpstream = true;     // 20261111 ZJH 候选都在计算的上游（形状匹配不在它上游）
    for (const FieldCand& c : pEd->rulesPickCandidates()) bAllUpstream = bAllUpstream && c.strNode != QStringLiteral("形状匹配") && c.strNode != kCalc;
    expect(bAllUpstream, "d: only upstream tools are candidates");
    pPage->setPickFn([](QWidget*, QString* pstrNode, QString* pstrField) {   // 20261111 ZJH 用例钩子代替真弹框
        *pstrNode = QStringLiteral("卡尺");     // 20261111 ZJH 选卡尺
        *pstrField = QStringLiteral("value");   // 20261111 ZJH 选它的 value
        return true;                            // 20261111 ZJH 点了确定
    });
    pT->setCurrentCell(1, kRuleColName);   // 20261111 ZJH 选中第二行
    setCell(pT, 1, kRuleColExpr, QStringLiteral("1 + "));   // 20261111 ZJH 先写成残缺的（插进引用才完整）
    pump(50);
    auto* pExpr = pPage->findChild<QLineEdit*>();   // 20261111 ZJH 选中行的表达式编辑框
    expect(pExpr != nullptr, "d: the expression editor is there");
    if (pExpr) pExpr->setCursorPosition(static_cast<int>(pExpr->text().size()));   // 20261111 ZJH 光标放到末尾
    QPushButton* pPick = buttonOf(pPage, QStringLiteral("插入字段…"));   // 20261111 ZJH 「插入字段…」
    expect(pPick && pPick->isEnabled(), "d: the insert-field button is enabled on a selected row");
    const int nIdx2 = pStack->index();   // 20261111 ZJH 点之前撤销栈的位置
    if (pPick) pPick->click();
    pump(100);
    vecRows.clear();
    expect(rowsFromJson(pRig->rules(), &vecRows, &strErr) && vecRows.size() == 2 && vecRows[1].strExpr == QStringLiteral("1 + {卡尺.value}"),
           "d: the picked reference lands in the expression and is written", pRig->rules());
    expect(pExpr && pExpr->text() == QStringLiteral("1 + {卡尺.value}") && pStack->index() == nIdx2 + 1, "d: editor shows it, one more undo step");
    const QString strCalc2 = pRig->rules();   // 20261111 ZJH 此刻方案里的规则

    // ---- e. 试跑后试算栏有值与判定（同窗口 setTrial 的数据口径：节点的 items 检查项） ----
    pT = tableOf(pPage);
    expect(cell(pT, 0, kRuleColValue) == QStringLiteral("—") && cell(pT, 0, kRuleColVerdict) == QStringLiteral("—"), "e: before a run the trial cells are placeholders");
    QVector<quartz::abi::CheckItem> vecItems;   // 20261111 ZJH 这一轮计算节点的两条检查项
    quartz::abi::CheckItem checkItemA;   // 20261111 ZJH 第一条：两倍，合格
    checkItemA.strName = QStringLiteral("两倍"); checkItemA.dValue = 20.0; checkItemA.bOk = true; checkItemA.strUnit = QStringLiteral("px");
    quartz::abi::CheckItem checkItemB;   // 20261111 ZJH 第二条：常数，不合格
    checkItemB.strName = QStringLiteral("常数"); checkItemB.dValue = 7.0; checkItemB.bOk = false; checkItemB.strUnit = QStringLiteral("mm");
    vecItems << checkItemA << checkItemB;
    injectCalcItems(pRunner, vecItems);
    pump(150);
    pT = tableOf(pPage);
    expect(cell(pT, 0, kRuleColValue) == QStringLiteral("20 px") && cell(pT, 0, kRuleColVerdict) == QStringLiteral("OK"), "e: a run fills the first row's value and verdict",
           cell(pT, 0, kRuleColValue) + QLatin1Char('/') + cell(pT, 0, kRuleColVerdict));
    expect(cell(pT, 1, kRuleColValue) == QStringLiteral("7 mm") && cell(pT, 1, kRuleColVerdict) == QStringLiteral("NG"), "e: the second row shows NG",
           cell(pT, 1, kRuleColValue) + QLatin1Char('/') + cell(pT, 1, kRuleColVerdict));
    // 20261111 ZJH 截图（套了主题的工作区，计算工具选中、试算栏有值）。只在手工设了环境变量 QZ_S1_SHOT（目标 png 路径）时落盘，供人工看版面；正式跑不设 = 不截、不写任何文件
    const QByteArray baShot = qgetenv("QZ_S1_SHOT");   // 20261111 ZJH 截图路径（空 = 不截）
    if (!baShot.isEmpty()) pWsW->grab().save(QString::fromLocal8Bit(baShot));
    // 20261111 ZJH 表里有没写对的行时试算栏回到占位（那一轮跑的不是这张表）
    pT->setCurrentCell(0, kRuleColName);
    setCell(pT, 0, kRuleColExpr, QStringLiteral("{卡尺.value} *"));
    pump(100);
    expect(pPage->hasPending() && cell(pT, 0, kRuleColValue) == QStringLiteral("—"), "e: a pending table shows placeholders in the trial cells");
    setCell(pT, 0, kRuleColExpr, QStringLiteral("{卡尺.value} * 2"));   // 20261111 ZJH 改回去
    pump(100);
    pT = tableOf(pPage);
    expect(!pPage->hasPending() && cell(pT, 0, kRuleColValue) == QStringLiteral("20 px"), "e: fixed again: the trial values are back", cell(pT, 0, kRuleColValue));
    const QString strCalc3 = pRig->rules();   // 20261111 ZJH 此刻方案里的规则

    // ---- f. 原文模式：写回 / 坏原文不写回 ----
    QPushButton* pRaw = buttonOf(pPage, QStringLiteral("原文…"));   // 20261111 ZJH 切到原文
    expect(pRaw != nullptr, "f: the raw button is there");
    if (pRaw) pRaw->click();
    pump(50);
    expect(pPage->isRawMode(), "f: raw mode");
    auto* pRawEdit = pPage->findChild<QPlainTextEdit*>();   // 20261111 ZJH 原文框
    QPushButton* pRawSave = buttonOf(pPage, QStringLiteral("写回原文"));   // 20261111 ZJH 「写回原文」
    expect(pRawEdit && pRawSave, "f: raw editor and save button");
    if (pRawEdit && pRawSave) {
        const QString strRawGood = QString::fromUtf8(R"JSON([{"name":"原文改","expr":"3 * 3","min":5}])JSON");   // 20261111 ZJH 一段写对的原文
        pRawEdit->setPlainText(strRawGood);
        pRawSave->click();
        pump(100);
        expect(norm(pRig->rules()) == norm(strRawGood), "f: a good raw text is written", pRig->rules());
        const QString strAfterGood = pRig->rules();   // 20261111 ZJH 写回之后方案里的规则
        const int nIdxRaw = pStack->index();          // 20261111 ZJH 撤销栈位置
        pRawEdit->setPlainText(QStringLiteral("[{\"name\": "));   // 20261111 ZJH 拆不开的原文
        pRawSave->click();
        pump(100);
        expect(pRig->rules() == strAfterGood && pStack->index() == nIdxRaw, "f: a broken raw text is not written", pRig->rules());
        pRawEdit->setPlainText(QString::fromUtf8(R"JSON([{"name":"原文坏表达式","expr":"1 +"}])JSON"));   // 20261111 ZJH 拆得开但表达式写坏
        pRawSave->click();
        pump(100);
        expect(pRig->rules() == strAfterGood && pStack->index() == nIdxRaw, "f: a raw text with a bad expression is not written either", pRig->rules());
        // 20261111 ZJH 原文模式里别处的无关刷新（改卡尺的参数会重摆工作区）不冲掉没写回的原文，也不把人从原文模式踢回表格
        const QString strRawDraft = QStringLiteral("[ 没写回的草稿 ]");   // 20261111 ZJH 一段没写回的原文
        pRawEdit->setPlainText(strRawDraft);
        expect(pEd->setParamValue(QStringLiteral("卡尺"), QStringLiteral("sigma"), 2.0, &strWhy), "f: change an unrelated param", strWhy);
        pump(100);
        expect(pPage->isRawMode() && pRawEdit->toPlainText() == strRawDraft, "f: an unrelated refresh keeps the unsaved raw text and the raw mode", pRawEdit->toPlainText());
        // 20261111 ZJH 回表格：原文要拆得开才切——先改回方案里那份
        pRawEdit->setPlainText(strAfterGood);
        QPushButton* pTab = buttonOf(pPage, QStringLiteral("表格"));   // 20261111 ZJH 切回表格
        expect(pTab != nullptr, "f: the table button is there in raw mode");
        if (pTab) pTab->click();
        pump(100);
        expect(!pPage->isRawMode(), "f: back to the table");
    }
    pT = tableOf(pPage);
    const QString strCalc4 = pRig->rules();   // 20261111 ZJH 此刻方案里的规则（一条「原文改」）

    // ---- g. 外部改 rules（setParamValue = 右栏「编辑…」同一条路；限值总表走 setRuleLimits 再写；撤销 / 重做）后表跟上 ----
    const QString strExt = QString::fromUtf8(R"JSON([{"name":"外改","expr":"5 + 5"},{"name":"外改二","expr":"2 * 2","max":9}])JSON");   // 20261111 ZJH 外部写入的规则
    expect(pEd->setParamValue(kCalc, QStringLiteral("rules"), strExt, &strWhy), "g: an external write of rules", strWhy);
    pump(100);
    pT = tableOf(pPage);
    expect(pT->rowCount() == 2 && cell(pT, 0, kRuleColName) == QStringLiteral("外改") && cell(pT, 1, kRuleColMax) == QStringLiteral("9"), "g: the table follows an external write",
           QString::number(pT->rowCount()) + QLatin1Char('/') + cell(pT, 0, kRuleColName));
    QString strLim, strLimErr;   // 20261111 ZJH 限值总表改限：规则名「外改二」上限 9 → 12、下限 0 → 1
    expect(setRuleLimits(pRig->rules(), QStringLiteral("外改二"), 1.0, 12.0, &strLim, &strLimErr), "g: setRuleLimits builds the new rules", strLimErr);
    expect(pEd->setParamValue(kCalc, QStringLiteral("rules"), strLim, &strWhy), "g: write the limit-sheet rules", strWhy);
    pump(100);
    pT = tableOf(pPage);
    expect(cell(pT, 1, kRuleColMin) == QStringLiteral("1") && cell(pT, 1, kRuleColMax) == QStringLiteral("12"), "g: the table follows a limit change",
           cell(pT, 1, kRuleColMin) + QLatin1Char('/') + cell(pT, 1, kRuleColMax));
    pEd->undoRedo(true);   // 20261111 ZJH 撤销改限
    pump(100);
    pT = tableOf(pPage);
    expect(cell(pT, 1, kRuleColMax) == QStringLiteral("9") && cell(pT, 1, kRuleColMin).isEmpty(), "g: undo of the external write puts the table back",
           cell(pT, 1, kRuleColMin) + QLatin1Char('/') + cell(pT, 1, kRuleColMax));
    pEd->undoRedo(false);  // 20261111 ZJH 重做
    pump(100);
    pT = tableOf(pPage);
    expect(cell(pT, 1, kRuleColMax) == QStringLiteral("12"), "g: redo brings it back", cell(pT, 1, kRuleColMax));
    // 20261111 ZJH 表里有没写对的行：无关刷新不冲掉；方案被别处改了才以方案为准
    pT->setCurrentCell(1, kRuleColName);
    setCell(pT, 1, kRuleColExpr, QStringLiteral("2 *"));   // 20261111 ZJH 写坏一行
    pump(100);
    expect(pPage->hasPending(), "g: a bad row is pending");
    const QString strPlanBefore = pRig->rules();   // 20261111 ZJH 方案里此刻的规则
    expect(pEd->setParamValue(QStringLiteral("卡尺"), QStringLiteral("sigma"), 3.0, &strWhy), "g: change an unrelated param again", strWhy);
    pump(100);
    pT = tableOf(pPage);
    expect(pPage->hasPending() && cell(pT, 1, kRuleColExpr) == QStringLiteral("2 *") && pRig->rules() == strPlanBefore, "g: an unrelated refresh keeps the user's pending row",
           cell(pT, 1, kRuleColExpr));
    expect(pEd->setParamValue(kCalc, QStringLiteral("rules"), strCalc4, &strWhy), "g: an external write while a row is pending", strWhy);
    pump(100);
    pT = tableOf(pPage);
    expect(!pPage->hasPending() && pT->rowCount() == 1 && cell(pT, 0, kRuleColName) == QStringLiteral("原文改"), "g: the solution wins when it was changed elsewhere (same as the old window)",
           QString::number(pT->rowCount()));
    // 20261111 ZJH 被方案拒绝（参数锁定）：表里那一行留着、消息说原因
    (void)strCalc2; (void)strCalc3;   // 20261111 ZJH 中间态仅用来分段，后面不再比
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 失败数交回
}

// 20261111 ZJH S5 撤窗回归：工作区里（含宿主给的任何一层）不许再有「更多设置…」入口——节点设置窗口整窗退役了，
// 留着它就是一颗点了没用 / 通向不存在的窗口的死按钮。按对象名与按钮文字两条路找，缺一不可（改了名字、换了控件类型也要抓得到）
bool hasMoreSettingsEntry(QWidget* pRoot) {
    if (!pRoot) return false;   // 20261111 ZJH 没有根就当没有入口（调用处另行断言根存在）
    if (pRoot->findChild<QWidget*>(QStringLiteral("wsMore"))) return true;   // 20261111 ZJH 旧对象名还在
    const QList<QAbstractButton*> lstBtns = pRoot->findChildren<QAbstractButton*>();   // 20261111 ZJH 全部按钮（含隐藏的）
    for (const QAbstractButton* pBtn : lstBtns) {
        if (pBtn->text().contains(QStringLiteral("更多设置"))) return true;   // 20261111 ZJH 按钮文字里还写着「更多设置」
    }
    return false;   // 20261111 ZJH 一个都没找到
}

// ============================================================================
// 场景 calcplaces：计算节点能出现的每一种场合都看得到规则表（节点设置窗口撤了，不再有「更多设置…」）
// ============================================================================
int scenarioCalcPlaces(const QString& strRoot) {
    // ---- ① 检测工位：检测排法（调机态）与旧样子（宿主没开检测排法 / 独立编辑器）----
    auto* pRig = new CalcRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    RulesPage* pPage = pEd->rulesPage();
    expect(pWs && pPage, "workspace and rules page found");
    if (!pWs || !pPage) return 1;
    QWidget* pWsW = showWorkspace(pEd, 1200, 420);
    (void)pWsW;
    // 20261111 ZJH S5 撤窗回归：节点设置窗口整窗退役，工作区（及预览条、规则页）没有「更多设置…」入口——选哪个工具都没有，见下面各处场合
    expect(!hasMoreSettingsEntry(pWs), "S5: the workspace has no More settings entry (the node setup window is gone)");
    expect(!hasMoreSettingsEntry(pEd->previewWidget()) && !hasMoreSettingsEntry(pEd->rulesPage()), "S5: neither the preview strip nor the rules page offers one");
    pWs->setFieldLayout(true);   // 20261111 ZJH 检测排法
    pEd->focusNode(QString::fromLatin1(kSt), kCalc);
    pump(100);
    expect(pWs->fieldLayout() && !hasMoreSettingsEntry(pWs), "place 1 (inspection layout): no More button for a calc tool (the rules table is right in the workspace)");
    expect(pWs->typePanelShown(QStringLiteral("Calc")) && tableOf(pPage) && tableOf(pPage)->rowCount() == 2, "place 1 (inspection layout): the rules table is in the workspace");
    pWs->setFieldLayout(false);   // 20261111 ZJH 旧样子（独立编辑器 / 宿主没开检测排法）
    pump(100);
    expect(!pWs->fieldLayout() && !hasMoreSettingsEntry(pWs), "place 2 (classic layout): no More button for a calc tool (the rules table is right in the workspace)");
    expect(pWs->typePanelShown(QStringLiteral("Calc")) && tableOf(pPage) && tableOf(pPage)->rowCount() == 2, "place 2 (classic layout): the rules table is in the workspace");
    // 20261111 ZJH 评审 建议 5 / 缺口 8：旧样子下宿主后放进来的预览条（计算工具选着、面板占着图像位）保持让位；离开计算工具后预览条还回
    {
        auto* pStripPlaces = qobject_cast<PreviewStrip*>(pEd->previewWidget());   // 20261111 ZJH 预览条
        expect(pStripPlaces != nullptr, "preview strip found");
        if (pStripPlaces) {
            pWs->setImageWidget(pStripPlaces);   // 20261111 ZJH 宿主在计算工具选着时才把预览条交给工作区
            pump(100);
            expect(pStripPlaces->isHidden(), "suggestion 5: an image widget handed over while the panel holds the image slot stays hidden");
            pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("卡尺"));
            pump(100);
            expect(!pStripPlaces->isHidden() && !pWs->typePanelShown(QStringLiteral("Calc")), "gap 8: classic layout: leaving the calc tool puts the preview strip back");
            pEd->focusNode(QString::fromLatin1(kSt), kCalc);
            pump(100);
            expect(pStripPlaces->isHidden() && pWs->typePanelShown(QStringLiteral("Calc")), "gap 8: and back on the calc tool it steps aside again");
        }
    }
    // 20261111 ZJH 旧样子里写回同样可撤销（走同一条 setParamValue）
    {
        QTableWidget* pT = tableOf(pPage);
        const QString strBefore = pRig->rules();
        setCell(pT, 0, kRuleColMax, QStringLiteral("50"));
        pump(100);
        expect(pRig->rules() != strBefore, "place 2 (classic layout): an edit is written", pRig->rules());
        pEd->undoRedo(true);
        pump(100);
        expect(pRig->rules() == strBefore, "place 2 (classic layout): and undone", pRig->rules());
    }
    // ---- ⑤ 群组里的计算节点：群组工作区没有规则表（与撤窗前的窗口能力对齐：窗口也只按单个节点开）----
    {
        ToolFlowView* pView = pEd->toolFlowView();
        expect(pView != nullptr, "tool flow view found");
        if (pView) {
            expect(pView->clickNode(QStringLiteral("卡尺")) && pView->ctrlClickNode(kCalc) && pView->groupSelection(), "group caliper + calc");
            pump(200);
            const QString strGroup = qv::groupOf(pRig->sol.station(QString::fromLatin1(kSt))->flow, kCalc);   // 20261111 ZJH 它们所在的组
            expect(!strGroup.isEmpty(), "grouped", strGroup);
            expect(pView->clickNode(strGroup), "click the group box");
            pump(200);
            expect(pWs->model().bGroup && !pWs->typePanelShown(QStringLiteral("Calc")) && !hasMoreSettingsEntry(pWs), "place 5 (group): no rules panel and no More button, same as the old window");
        }
    }

    // ---- ③ 对位工位：位置工位（非装配主干，规则表露出）/ 装配主干（结构锁着，规则表不用搬）----
    auto* pRig2 = new CalcRig();   // 20261111 ZJH 第二套（装配方案）
    QString strPos, strTrunk, strTrunkNode;   // 20261111 ZJH 位置工位名、主干工位名、主干第一个节点
    expect(pRig2->setUp(strRoot + QStringLiteral("/asm"), [&](qv::Solution& sol) {
        sol = qv::Solution::makeEmpty(QStringLiteral("对位"));   // 20261111 ZJH 空方案
        sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
        sol.cameras.insert(QStringLiteral("相机2"), QJsonObject());
        quartz::assembly::AssemblyDef def = quartz::assembly::defaultAssemblyDef({QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
        quartz::assembly::addMissingCalibPoints(&def);   // 20261111 ZJH 同新建方案框
        quartz::assembly::AsmTableChange chg;
        QString strErr;
        if (!quartz::assembly::createAssemblyStation(&sol, QStringLiteral("对位1"), def, &chg, &strErr)) { std::printf("FAIL createAssemblyStation %s\n", qPrintable(strErr)); ++g_nFails; return QString(); }
        strTrunk = QStringLiteral("对位1");   // 20261111 ZJH 主干工位
        strPos = quartz::assembly::positionStationName(QStringLiteral("对位1"), def.vecPositions.value(0).strName);   // 20261111 ZJH 第一个位置的位置工位
        for (qv::StationDef& d : sol.stations) {
            if (d.strName == strTrunk && !d.flow.nodes.isEmpty()) strTrunkNode = d.flow.nodes.first().strName;   // 20261111 ZJH 主干第一个节点
            if (d.strName != strPos) continue;   // 20261111 ZJH 只往位置工位里加
            qv::FlowNode calc = mk(kCalc, QStringLiteral("Calc"));   // 20261111 ZJH 现场自己加的计算节点
            calc.params.set(QStringLiteral("rules"), QString::fromUtf8(R"JSON([{"name":"位置计算","expr":"1 + 2"}])JSON"));
            d.flow.nodes.push_back(calc);
        }
        return strPos;   // 20261111 ZJH 打开位置工位
    }), "assembly rig set up (position station)");
    if (pRig2->pEditor && pRig2->pEditor->currentStation() == strPos) {
        FlowEditController* pEd2 = pRig2->pEditor.get();
        ToolWorkspace* pWs2 = pEd2->toolWorkspace();
        RulesPage* pPage2 = pEd2->rulesPage();
        showWorkspace(pEd2, 1200, 420);
        pWs2->setFieldLayout(true);
        pEd2->focusNode(strPos, kCalc);
        pump(100);
        expect(!hasMoreSettingsEntry(pWs2), "place 3 (alignment position station): no More button for a calc tool");
        expect(pWs2->typePanelShown(QStringLiteral("Calc")) && tableOf(pPage2) && tableOf(pPage2)->rowCount() == 1 && cell(tableOf(pPage2), 0, kRuleColName) == QStringLiteral("位置计算"),
               "place 3 (alignment position station): the rules table is in the workspace");
        // 20261111 ZJH 装配主干：结构锁着——原来窗口也打不开，规则表不需要搬到这里
        pEd2->openStation(strTrunk);
        pump(100);
        if (!strTrunkNode.isEmpty()) pEd2->focusNode(strTrunk, strTrunkNode);
        pump(100);
        expect(!pEd2->structureLock().isEmpty() && !hasMoreSettingsEntry(pWs2), "place 4 (assembly trunk): no More button (structure locked), so nothing to move");
    }
    return g_nFails == 0 ? 0 : 1;
}


// ============================================================================
// 20261111 ZJH S1 评审修正的场景（calcauto / calcswitch / calcreject / calcuser）
// ============================================================================

// 20261111 ZJH 搭「富」方案：S1（图像源 → {形状匹配, 卡尺 → {计算, 计算2, 计算锁（规则参数锁定）}}）、S2（图像源 → 计算，规则与 S1 的不同）
std::function<QString(qv::Solution&)> richBuilder() {
    return [](qv::Solution& sol) {
        qv::StationDef st;   // 20261111 ZJH S1
        st.strName = QString::fromLatin1(kSt);
        st.strExecutor = QStringLiteral("local");
        st.flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"))
                      << mk(QStringLiteral("卡尺"), QStringLiteral("Caliper")) << mk(kCalc, QStringLiteral("Calc"))
                      << mk(QStringLiteral("计算2"), QStringLiteral("Calc")) << mk(QStringLiteral("计算锁"), QStringLiteral("Calc"));
        st.flow.nodes[3].params.set(QStringLiteral("rules"), rules0());   // 20261111 ZJH 计算：起始两条
        st.flow.nodes[4].params.set(QStringLiteral("rules"), QString::fromUtf8(R"JSON([{"name":"第二个","expr":"4 * 4"}])JSON"));   // 20261111 ZJH 计算2
        st.flow.nodes[5].params.set(QStringLiteral("rules"), QString::fromUtf8(R"JSON([{"name":"锁着的","expr":"6 * 6"}])JSON"));   // 20261111 ZJH 计算锁
        st.flow.nodes[5].extra.insert(QLatin1String(qv::kLockedParamsKey), QJsonArray{QStringLiteral("rules")});   // 20261111 ZJH 规则参数锁定
        st.flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("形状匹配")} << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺")}
                      << qv::FlowEdge{QStringLiteral("卡尺"), kCalc} << qv::FlowEdge{QStringLiteral("卡尺"), QStringLiteral("计算2")}
                      << qv::FlowEdge{QStringLiteral("卡尺"), QStringLiteral("计算锁")};
        sol.stations.push_back(st);   // 20261111 ZJH 进方案
        qv::StationDef st2;   // 20261111 ZJH S2
        st2.strName = QStringLiteral("S2");
        st2.strExecutor = QStringLiteral("local");
        st2.flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(kCalc, QStringLiteral("Calc"));
        st2.flow.nodes[1].params.set(QStringLiteral("rules"), QString::fromUtf8(R"JSON([{"name":"二站","expr":"2 + 2"}])JSON"));
        st2.flow.edges << qv::FlowEdge{QStringLiteral("图像源"), kCalc};
        sol.stations.push_back(st2);   // 20261111 ZJH 进方案
        return QString::fromLatin1(kSt);   // 20261111 ZJH 打开 S1
    };
}

// 20261111 ZJH 打开表格某格的就地编辑器、写进 strText 并把焦点留在编辑器里（不提交）；返回编辑器（取不到 = 空，失败已记）
QLineEdit* openCellEditor(QTableWidget* pT, int nRow, int nCol, const QString& strText) {
    QTableWidgetItem* pItem = itemAt(pT, nRow, nCol, "cell for the editor exists");   // 20261111 ZJH 那一格
    if (!pItem) return nullptr;   // 20261111 ZJH 没有格
    pT->setCurrentItem(pItem);    // 20261111 ZJH 选中它
    pT->editItem(pItem);          // 20261111 ZJH 开编辑器
    pump(30);
    QLineEdit* pEditor = pT->viewport()->findChild<QLineEdit*>();   // 20261111 ZJH 就地编辑器
    expect(pEditor != nullptr, "the in-place cell editor opened");
    if (!pEditor) return nullptr;
    pEditor->setText(strText);   // 20261111 ZJH 写进去
    pEditor->setFocus();         // 20261111 ZJH 焦点留在编辑器里
    pump(30);
    expect(QApplication::focusWidget() == pEditor, "the cell editor holds the focus (precondition)");
    return pEditor;
}

// 20261111 ZJH 方案里某工位某节点的规则拆出的行（拆不开 = 空表）
QVector<RuleRow> planRows(const CalcRig* pRig, const QString& strSt, const QString& strNode) {
    QVector<RuleRow> vecRows;   // 20261111 ZJH 拆出的行
    QString strErr;            // 20261111 ZJH 拆不开的原因
    rowsFromJson(pRig->liveParam(strSt, strNode, QStringLiteral("rules")), &vecRows, &strErr);
    return vecRows;
}

// ---- calcauto：「改了就跑」开着，选中计算工具时改规则自动重跑、撤销后补跑，试算栏不把旧判定当现在的（评审 I1）----
int scenarioCalcAuto(const QString& strRoot) {
    const QString strDir = strRoot + QStringLiteral("/imgs");   // 20261111 ZJH 图片文件夹（一张灰图）
    QDir().mkpath(strDir);
    {
        HalconCpp::HImage hoImg;   // 20261111 ZJH 造一张图
        hoImg.GenImageConst("byte", 200, 200);
        hoImg.WriteImage("png", 0, (strDir + QStringLiteral("/p_01.png")).toStdString().c_str());
    }
    HalconView::setBufferWindowForTest(true);   // 20261111 ZJH 离屏开内存窗口（同钉图用例）
    auto* pRig = new CalcRig();
    expect(pRig->setUp(strRoot, [strDir](qv::Solution& sol) {
        qv::StationDef st;   // 20261111 ZJH 图像源（文件夹）→ 计算
        st.strName = QString::fromLatin1(kSt);
        st.strExecutor = QStringLiteral("local");
        st.flow.nodes << mk(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << mk(kCalc, QStringLiteral("Calc"));
        st.flow.nodes[0].params.set(QStringLiteral("source"), QStringLiteral("folder"));
        st.flow.nodes[0].params.set(QStringLiteral("imageFile"), strDir);
        st.flow.nodes[1].params.set(QStringLiteral("rules"), QString::fromUtf8(R"JSON([{"name":"常数","expr":"5","min":1,"max":10}])JSON"));
        st.flow.edges << qv::FlowEdge{QStringLiteral("图像源"), kCalc};
        sol.stations.push_back(st);
        return QString::fromLatin1(kSt);
    }), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    RulesPage* pPage = pEd->rulesPage();
    auto* pStrip = qobject_cast<PreviewStrip*>(pEd->previewWidget());
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();
    expect(pWs && pPage && pStrip && pRunner, "parts found");
    if (!pWs || !pPage || !pStrip || !pRunner) return 1;
    int* pnRuns = new int(0);   // 20261111 ZJH 试跑完成的次数（收尾直接终止进程，故意不释放）
    QObject::connect(pRunner, &LocalFlowRunner::finished, pEd, [pnRuns](const quartz::ui::LocalRunResult&) { ++*pnRuns; });
    const auto fnWaitRuns = [pnRuns](int nWant) {   // 20261111 ZJH 等试跑到第 nWant 次（最多 8 s），再推一会让收尾跟上
        for (int i = 0; i < 160 && *pnRuns < nWant; ++i) pump(50);
        pump(250);
        return *pnRuns >= nWant;
    };
    AppSettings::setAutoRunOnChange(true);   // 20261111 ZJH 「改了就跑」开着（评审 I1：原用例关着它，没覆盖）
    showWorkspace(pEd, 1200, 520);
    pWs->setFieldLayout(true);
    pWs->setImageWidget(pStrip);   // 20261111 ZJH 同宿主：预览条交给工作区（露面 = 调机画面露着，进工位补跑一遍）
    pump(100);
    expect(fnWaitRuns(1), "the setup view showing runs the flow once by itself");
    pEd->focusNode(QString::fromLatin1(kSt), kCalc);
    pump(300);
    QTableWidget* pT = tableOf(pPage);
    expect(pT && pStrip->isHidden() && pWs->typePanelShown(QStringLiteral("Calc")), "the calc tool is selected: rules panel shows, the preview steps aside");
    if (!pT) return 1;
    expect(cell(pT, 0, kRuleColValue) == QStringLiteral("5") && cell(pT, 0, kRuleColVerdict) == QStringLiteral("OK"), "after the run the trial cells show the value and OK",
           cell(pT, 0, kRuleColValue) + QLatin1Char('/') + cell(pT, 0, kRuleColVerdict));
    // 20261111 ZJH 改一格 → 自动重跑发生、试算栏刷新（上限 10 → 3：5 越限 = NG）
    int nBefore = *pnRuns;   // 20261111 ZJH 改之前的次数
    setCell(pT, 0, kRuleColMax, QStringLiteral("3"));
    expect(fnWaitRuns(nBefore + 1), "I1: editing a rule with the rules panel showing reruns the flow (the preview strip is hidden)");
    expect(cell(pT, 0, kRuleColVerdict) == QStringLiteral("NG"), "I1: the trial cell shows the new verdict NG", cell(pT, 0, kRuleColVerdict));
    // 20261111 ZJH Ctrl+Z：表回旧值；试算栏不再显示旧判定（NG 是上限 3 的判定）；补跑发生后回到 OK
    nBefore = *pnRuns;
    pEd->undoRedo(true);
    pump(60);   // 20261111 ZJH 补跑去抖 300 ms 还没到
    expect(cell(pT, 0, kRuleColMax) == QStringLiteral("10"), "I1: undo puts the table back", cell(pT, 0, kRuleColMax));
    expect(cell(pT, 0, kRuleColVerdict) != QStringLiteral("NG"), "I1: right after undo the old verdict is not shown as the current one", cell(pT, 0, kRuleColVerdict));
    expect(fnWaitRuns(nBefore + 1), "I1: undo queues a catch-up run (the rules panel counts as the setup view)");
    expect(cell(pT, 0, kRuleColVerdict) == QStringLiteral("OK"), "I1: after the catch-up run the verdict is OK again", cell(pT, 0, kRuleColVerdict));
    // 20261111 ZJH 离开计算：预览条重新露出（Show 过滤器排的补跑核出全是新的、不白跑）
    nBefore = *pnRuns;
    pEd->focusNode(QString::fromLatin1(kSt), QStringLiteral("图像源"));
    pump(900);
    expect(!pStrip->isHidden() && *pnRuns == nBefore, "leaving the calc tool: the preview is back and no needless rerun happens", QString::number(*pnRuns - nBefore));
    return g_nFails == 0 ? 0 : 1;
}

// ---- calcswitch：规则面板里的编辑器开着换选中，不丢输入、不写错节点、不在重建中途提交（评审 I2）+ 离开时有没写对的行说一句（建议 4）----
int scenarioCalcSwitch(const QString& strRoot) {
    auto* pRig = new CalcRig();
    expect(pRig->setUp(strRoot, richBuilder()), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    RulesPage* pPage = pEd->rulesPage();
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());
    expect(pWs && pPage && pBar, "parts found");
    if (!pWs || !pPage || !pBar) return 1;
    AppSettings::setAutoRunOnChange(false);
    showWorkspace(pEd, 1200, 520);
    pWs->setFieldLayout(true);
    pump(100);
    const QString kSt1 = QString::fromLatin1(kSt);   // 20261111 ZJH 工位名
    const QString strCalc2 = QStringLiteral("计算2");   // 20261111 ZJH 另一个计算节点
    const QString strRules2 = pRig->liveParam(kSt1, strCalc2, QStringLiteral("rules"));   // 20261111 ZJH 计算2 的起始规则
    QTableWidget* pT = tableOf(pPage);
    if (!pT) return 1;
    // 20261111 ZJH 一种换法：开编辑器写「改名」→ 做 fnSwitch → 断言写到旧节点、没写错节点、卡片行不重复、没有「不在流程里」
    const auto fnCase = [&](const char* szCase, const std::function<void()>& fnSwitch, const QString& strTarget) {
        pEd->focusNode(kSt1, strTarget);   // 20261111 ZJH 先干净地选到目标，记下它的卡片行（基准：没有编辑器开着时的样子）
        pump(150);
        const QStringList lstBasePred = pWs->cardNodes(0), lstBaseSucc = pWs->cardNodes(1);   // 20261111 ZJH 目标节点的前序 / 后续卡片基准
        pEd->focusNode(kSt1, kCalc);
        pump(150);
        pEd->setParamValue(kCalc, QStringLiteral("rules"), rules0(), nullptr);   // 20261111 ZJH 每种换法都从同一份起始规则起
        pump(100);
        pBar->setHint(QString(), false);   // 20261111 ZJH 清掉顶栏旧提示
        const QString strRules2Before = pRig->liveParam(kSt1, strCalc2, QStringLiteral("rules"));   // 20261111 ZJH 计算2 换之前
        QLineEdit* pEditor = openCellEditor(pT, 0, kRuleColName, QStringLiteral("改名"));   // 20261111 ZJH 开着编辑器、写了「改名」
        if (!pEditor) return;
        fnSwitch();   // 20261111 ZJH 换选中（不抢焦点的那种）
        pump(200);
        const QVector<RuleRow> vecOld = planRows(pRig, kSt1, kCalc);   // 20261111 ZJH 旧节点方案里的行
        expect(vecOld.value(0).strName == QStringLiteral("改名"), szCase, QStringLiteral("old node rows[0].name=%1").arg(vecOld.value(0).strName));   // 20261111 ZJH 输入没丢、写到旧节点
        expect(pRig->liveParam(kSt1, strCalc2, QStringLiteral("rules")) == strRules2Before, szCase, "the other calc node was not written");   // 20261111 ZJH 没写错节点
        expect(!pBar->hintText().contains(QStringLiteral("不在流程里")), szCase, pBar->hintText());   // 20261111 ZJH 没有「不在流程里」
        const QStringList lstPred = pWs->cardNodes(0), lstSucc = pWs->cardNodes(1);   // 20261111 ZJH 前序 / 后续卡片
        expect(lstPred == lstBasePred && lstSucc == lstBaseSucc, szCase,
               QStringLiteral("cards pred=%1 succ=%2 (base %3 / %4)").arg(lstPred.join(QLatin1Char(','))).arg(lstSucc.join(QLatin1Char(','))).arg(lstBasePred.join(QLatin1Char(','))).arg(lstBaseSucc.join(QLatin1Char(','))));   // 20261111 ZJH 卡片行与基准一样（不重复、不缺）
    };
    // 20261111 ZJH 换到另一个计算节点（程序选中）
    fnCase("I2 case 1: switching to another calc tool commits the open editor to the old node", [&] { pEd->focusNode(kSt1, strCalc2); }, strCalc2);
    expect(pEd->currentNode() == strCalc2 && cell(pT, 0, kRuleColName) == QStringLiteral("第二个"), "I2 case 1: the table now shows the other calc tool's rules",
           cell(pT, 0, kRuleColName));
    // 20261111 ZJH 换到非计算节点（卡尺：它的后续是三个计算节点）
    fnCase("I2 case 2: switching to a non-calc tool commits the open editor to the old node", [&] { pEd->focusNode(kSt1, QStringLiteral("卡尺")); }, QStringLiteral("卡尺"));
    // 20261111 ZJH 经前序卡片双击换选中（卡尺）
    fnCase("I2 case 3: double-clicking the predecessor card commits the open editor to the old node", [&] { pWs->activateCard(QStringLiteral("卡尺")); }, QStringLiteral("卡尺"));
    // 20261111 ZJH 表达式框开着（光标在下面的编辑框里，写了一半的表达式）换选中：写对的写回旧节点
    {
        pEd->focusNode(kSt1, kCalc);
        pump(150);
        pEd->setParamValue(kCalc, QStringLiteral("rules"), rules0(), nullptr);
        pump(100);
        pT->setCurrentCell(1, kRuleColName);
        auto* pExpr = pPage->findChild<QLineEdit*>();   // 20261111 ZJH 表达式框
        expect(pExpr != nullptr, "the expression box found");
        if (pExpr) {
            pExpr->setFocus();
            pExpr->selectAll();
            QTest::keyClicks(pExpr, QStringLiteral("8 + 8"));   // 20261111 ZJH 敲新表达式、不回车
            expect(QApplication::focusWidget() == pExpr, "the expression box holds the focus (precondition)");
            pEd->focusNode(kSt1, strCalc2);
            pump(200);
            expect(planRows(pRig, kSt1, kCalc).value(1).strExpr == QStringLiteral("8 + 8"), "I2: the expression box text is committed to the old node on a selection change",
                   planRows(pRig, kSt1, kCalc).value(1).strExpr);
            expect(pRig->liveParam(kSt1, strCalc2, QStringLiteral("rules")) == strRules2, "I2: the other calc tool is untouched by the expression box commit");
        }
    }
    // 20261111 ZJH 建议 4：写错的行（提交不了）换选中——顶栏说一句，方案没变；回来表里是方案那份
    {
        pEd->focusNode(kSt1, kCalc);
        pump(150);
        pEd->setParamValue(kCalc, QStringLiteral("rules"), rules0(), nullptr);
        pump(100);
        const QString strPlanKeep = pRig->liveParam(kSt1, kCalc, QStringLiteral("rules"));
        setCell(pT, 1, kRuleColExpr, QStringLiteral("1 + "));   // 20261111 ZJH 写错一行
        pump(60);
        expect(pPage->hasPending(), "a bad row is pending");
        pBar->setHint(QString(), false);
        pEd->focusNode(kSt1, QStringLiteral("卡尺"));
        pump(150);
        expect(pBar->hintText().contains(QStringLiteral("没写对")) && pBar->hintText().contains(kCalc), "suggestion 4: leaving with a bad row says so on the tool bar", pBar->hintText());
        expect(pRig->liveParam(kSt1, kCalc, QStringLiteral("rules")) == strPlanKeep, "suggestion 4: the solution keeps the last good rules");
        pEd->focusNode(kSt1, kCalc);
        pump(150);
        expect(!pPage->hasPending() && cell(pT, 1, kRuleColExpr) == QStringLiteral("1 + 1"), "suggestion 4: coming back shows the solution's rules", cell(pT, 1, kRuleColExpr));
    }
    return g_nFails == 0 ? 0 : 1;
}

// ---- calcreject：写回被拒三种（没权限 / 参数锁定 / 引用闸 + 仍然写入）与只读态（评审 I3、建议 2、建议 8）----
int scenarioCalcReject(const QString& strRoot) {
    auto* pRig = new CalcRig();
    expect(pRig->setUp(strRoot, richBuilder()), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    RulesPage* pPage = pEd->rulesPage();
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());
    expect(pWs && pPage && pBar, "parts found");
    if (!pWs || !pPage || !pBar) return 1;
    AppSettings::setAutoRunOnChange(false);
    showWorkspace(pEd, 1200, 520);
    pWs->setFieldLayout(true);
    const QString kSt1 = QString::fromLatin1(kSt);
    pEd->focusNode(kSt1, kCalc);
    pump(150);
    QTableWidget* pT = tableOf(pPage);
    if (!pT) return 1;
    const QUndoStack* pStack = pEd->draftModel().undoStack();
    expect(!pPage->isReadOnly() && pPage->findChild<QPushButton*>() != nullptr, "a writable setup: the table is not read-only");
    // 20261111 ZJH 每一种拒绝后的共同断言：方案没变、栈没多、表里留着待写行、消息行含原因
    const auto fnRejected = [&](const char* szCase, const QString& strPlanBefore, int nIdxBefore, const QString& strReason) {
        expect(pRig->liveParam(kSt1, kCalc, QStringLiteral("rules")) == strPlanBefore, szCase, "the solution changed");
        expect(pStack->index() == nIdxBefore, szCase, QStringLiteral("undo stack grew: %1 -> %2").arg(nIdxBefore).arg(pStack->index()));
        expect(pPage->hasPending(), szCase, "hasPending should be true");
        expect(pPage->messageText().contains(strReason), szCase, QStringLiteral("message=%1").arg(pPage->messageText()));
    };
    // ---- 没「改参数」权限 ----
    {
        PermGuard::instance().login(QStringLiteral("op"), Role::Operator);   // 20261111 ZJH 操作员：没有改参数能力（userChanged → 规则表只读）
        pump(100);
        expect(pPage->isReadOnly() && pPage->messageText().contains(QStringLiteral("不能改参数")), "suggestion 2: no permission: the table is read-only and says why", pPage->messageText());
        expect(pT->editTriggers() == QAbstractItemView::NoEditTriggers, "suggestion 2: read-only: no in-place cell editor");
        QPushButton* pAdd = buttonOf(pPage, QStringLiteral("添加"));
        expect(pAdd && !pAdd->isEnabled(), "suggestion 2: read-only: the add button is disabled");
        QComboBox* pLevel = qobject_cast<QComboBox*>(pT->cellWidget(0, kRuleColLevel));
        expect(pLevel && !pLevel->isEnabled(), "suggestion 2: read-only: the level drop-down is disabled");
        const QString strPlan = pRig->liveParam(kSt1, kCalc, QStringLiteral("rules"));
        const int nIdx = pStack->index();
        setCell(pT, 0, kRuleColMax, QStringLiteral("7"));   // 20261111 ZJH 程序硬写一格（绕过只读，验写回闸门）
        pump(100);
        fnRejected("I3 no permission: the write is refused", strPlan, nIdx, QStringLiteral("不能改参数"));
        PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);   // 20261111 ZJH 工程师回来
        pump(100);
        expect(!pPage->isReadOnly(), "suggestion 2: permission back: writable again");
        pEd->focusNode(kSt1, QStringLiteral("卡尺"));   // 20261111 ZJH 没写进的那一行（待写）随离开作废，回来表里是方案那份
        pump(100);
        pEd->focusNode(kSt1, kCalc);
        pump(150);
        expect(!pPage->hasPending() && cell(pT, 0, kRuleColMax) == QStringLiteral("100"), "suggestion 2: after re-selecting the table shows the solution's rules", cell(pT, 0, kRuleColMax));
        expect(pT->editTriggers() != QAbstractItemView::NoEditTriggers, "suggestion 2: editable again");
    }
    // ---- 生产态（建议 2 / 建议 8）----
    {
        QLineEdit* pEditor = openCellEditor(pT, 0, kRuleColMax, QStringLiteral("55"));   // 20261111 ZJH 调机态里开着编辑器、写了 55
        const QString strPlan = pRig->liveParam(kSt1, kCalc, QStringLiteral("rules"));
        const int nIdx = pStack->index();
        AppMode::instance().setMode(AppMode::Mode::Run);   // 20261111 ZJH 切到生产态（规则表只读；开着的编辑器随后失焦提交）
        pump(50);
        expect(pPage->isReadOnly() && pPage->messageText().contains(QStringLiteral("调机态")), "suggestion 2: production state: read-only with the reason", pPage->messageText());
        if (pEditor) pEditor->clearFocus();   // 20261111 ZJH 失焦提交：不许在生产态写进方案
        pump(100);
        fnRejected("suggestion 8: an editor committing after the switch to production does not write", strPlan, nIdx, QStringLiteral("调机态"));
        AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261111 ZJH 回调机态
        pump(100);
        expect(!pPage->isReadOnly(), "back in setup: writable again");
        pEd->focusNode(kSt1, QStringLiteral("卡尺"));   // 20261111 ZJH 重选一次：没写进的那行作废
        pump(100);
        pEd->focusNode(kSt1, kCalc);
        pump(150);
    }
    // ---- 参数锁定（「计算锁」的 rules 被锁）----
    {
        pEd->focusNode(kSt1, QStringLiteral("计算锁"));
        pump(150);
        expect(pPage->isReadOnly() && pPage->messageText().contains(QStringLiteral("锁定")), "suggestion 2: a locked param: read-only and says so", pPage->messageText());
        const QString strPlan = pRig->liveParam(kSt1, QStringLiteral("计算锁"), QStringLiteral("rules"));
        const int nIdx = pStack->index();
        setCell(pT, 0, kRuleColMax, QStringLiteral("9"));
        pump(100);
        expect(pRig->liveParam(kSt1, QStringLiteral("计算锁"), QStringLiteral("rules")) == strPlan && pStack->index() == nIdx, "I3 locked param: the write is refused, nothing changed");
        expect(pPage->hasPending() && pPage->messageText().contains(QStringLiteral("锁定")), "I3 locked param: pending and the message has the reason", pPage->messageText());
        pEd->focusNode(kSt1, kCalc);
        pump(150);
    }
    // ---- 引用闸：写进上游不存在的引用 → 拦下、挂「仍然写入」；点了才写，表跟上 ----
    {
        const QString strPlan = pRig->liveParam(kSt1, kCalc, QStringLiteral("rules"));
        const int nIdx = pStack->index();
        pT->setCurrentCell(1, kRuleColName);
        setCell(pT, 1, kRuleColExpr, QStringLiteral("{不存在的节点.x} + 1"));   // 20261111 ZJH 语法对、引用错
        pump(100);
        fnRejected("I3 reference gate: the write is refused", strPlan, nIdx, QStringLiteral("引用"));
        expect(pBar->hintActionText() == QStringLiteral("仍然写入"), "I3 reference gate: the tool bar offers to write anyway", pBar->hintText());
        expect(pBar->triggerHintAction(), "press write anyway");
        pump(150);
        expect(planRows(pRig, kSt1, kCalc).value(1).strExpr == QStringLiteral("{不存在的节点.x} + 1") && pStack->index() == nIdx + 1, "I3 reference gate: written anyway, one undo step",
               planRows(pRig, kSt1, kCalc).value(1).strExpr);
        expect(!pPage->hasPending() && cell(pT, 1, kRuleColExpr) == QStringLiteral("{不存在的节点.x} + 1"), "I3 reference gate: pending cleared, the table follows");
        expect(!pBar->hintText().contains(QStringLiteral("已作废")), "write anyway does not report the pending row as discarded", pBar->hintText());
    }
    return g_nFails == 0 ? 0 : 1;
}

// ---- calcuser：真实用户路径的写回（表达式框回车、级别下拉、添加 / 删除 / 上移 / 下移）、改名 / 删除 / 换工位、真实选字段弹框（缺口 4、5、6）----
int scenarioCalcUser(const QString& strRoot) {
    auto* pRig = new CalcRig();
    expect(pRig->setUp(strRoot, richBuilder()), "rig set up");
    FlowEditController* pEd = pRig->pEditor.get();
    ToolWorkspace* pWs = pEd->toolWorkspace();
    RulesPage* pPage = pEd->rulesPage();
    auto* pRunner = pEd->findChild<LocalFlowRunner*>();
    expect(pWs && pPage && pRunner, "parts found");
    if (!pWs || !pPage || !pRunner) return 1;
    AppSettings::setAutoRunOnChange(false);
    showWorkspace(pEd, 1200, 520);
    pWs->setFieldLayout(true);
    primeTrialEpoch(pEd, pRunner);
    const QString kSt1 = QString::fromLatin1(kSt);
    pEd->focusNode(kSt1, kCalc);
    pump(150);
    QTableWidget* pT = tableOf(pPage);
    if (!pT) return 1;
    const QUndoStack* pStack = pEd->draftModel().undoStack();
    int nIdx = pStack->index();   // 20261111 ZJH 撤销栈位置（每个动作后核「恰好 +1」）
    // 20261111 ZJH 每个动作做完核：撤销栈恰好多一步
    const auto fnOneStep = [&](const char* szWhat) {
        expect(pStack->index() == nIdx + 1, szWhat, QStringLiteral("stack %1 -> %2").arg(nIdx).arg(pStack->index()));
        nIdx = pStack->index();
    };
    // ---- 表达式框敲字回车 ----
    pT->setCurrentCell(1, kRuleColName);
    auto* pExpr = pPage->findChild<QLineEdit*>();
    expect(pExpr != nullptr, "the expression box found");
    if (pExpr) {
        pExpr->setFocus();
        pExpr->selectAll();
        QTest::keyClicks(pExpr, QStringLiteral("7 + 7"));
        QTest::keyClick(pExpr, Qt::Key_Return);   // 20261111 ZJH 回车 = 提交
        pump(100);
        expect(planRows(pRig, kSt1, kCalc).value(1).strExpr == QStringLiteral("7 + 7"), "gap 4: Enter in the expression box writes the rule", planRows(pRig, kSt1, kCalc).value(1).strExpr);
        fnOneStep("gap 4: the expression box Enter is one undo step");
    }
    // ---- 级别下拉 ----
    {
        auto* pLevel = qobject_cast<QComboBox*>(pT->cellWidget(0, kRuleColLevel));
        expect(pLevel != nullptr, "the level drop-down found");
        if (pLevel) {
            pLevel->setCurrentIndex(1);   // 20261111 ZJH 「提示」
            pump(100);
            expect(planRows(pRig, kSt1, kCalc).value(0).bWarn, "gap 4: the level drop-down writes Warn");
            fnOneStep("gap 4: the level change is one undo step");
        }
    }
    // ---- 添加（空行先写不进去，补全名字和表达式后才写：一步）----
    {
        QPushButton* pAdd = buttonOf(pPage, QStringLiteral("添加"));
        expect(pAdd != nullptr, "the add button found");
        if (pAdd) pAdd->click();
        pump(100);
        expect(planRows(pRig, kSt1, kCalc).size() == 2 && pPage->hasPending() && pStack->index() == nIdx, "gap 4: add: an empty row is not written", QString::number(planRows(pRig, kSt1, kCalc).size()));
        if (QLineEdit* pAutoEditor = pT->viewport()->findChild<QLineEdit*>()) QTest::keyClick(pAutoEditor, Qt::Key_Escape);   // 20261111 ZJH 添加后自动开了名称格编辑器：Esc 取消（别让它之后失焦把空名字提交了）
        pump(30);
        setCell(pT, 2, kRuleColName, QStringLiteral("新增"));
        setCell(pT, 2, kRuleColExpr, QStringLiteral("9"));
        pump(100);
        expect(planRows(pRig, kSt1, kCalc).size() == 3 && planRows(pRig, kSt1, kCalc).value(2).strName == QStringLiteral("新增"), "gap 4: add: the completed row is written");
        fnOneStep("gap 4: add is one undo step");
    }
    // ---- 上移 / 下移 / 删除 ----
    {
        pT->setCurrentCell(2, kRuleColName);
        QPushButton* pUp = buttonOf(pPage, QStringLiteral("上移"));
        if (pUp) pUp->click();
        pump(100);
        expect(planRows(pRig, kSt1, kCalc).value(1).strName == QStringLiteral("新增"), "gap 4: move up writes the new order", planRows(pRig, kSt1, kCalc).value(1).strName);
        fnOneStep("gap 4: move up is one undo step");
        QPushButton* pDown = buttonOf(pPage, QStringLiteral("下移"));
        if (pDown) pDown->click();
        pump(100);
        expect(planRows(pRig, kSt1, kCalc).value(2).strName == QStringLiteral("新增"), "gap 4: move down writes the new order", planRows(pRig, kSt1, kCalc).value(2).strName);
        fnOneStep("gap 4: move down is one undo step");
        QPushButton* pDel = buttonOf(pPage, QStringLiteral("删除"));
        if (pDel) pDel->click();
        pump(100);
        expect(planRows(pRig, kSt1, kCalc).size() == 2, "gap 4: delete writes the shorter rules", QString::number(planRows(pRig, kSt1, kCalc).size()));
        fnOneStep("gap 4: delete is one undo step");
    }
    // ---- 1 s 内连续两次编辑仍是两步（LiveParamsCommand 不合并）----
    {
        setCell(pT, 0, kRuleColMin, QStringLiteral("3"));
        setCell(pT, 0, kRuleColMin, QStringLiteral("4"));
        pump(60);
        expect(pStack->index() == nIdx + 2, "gap 4: two edits within a second stay two undo steps", QStringLiteral("stack %1 -> %2").arg(nIdx).arg(pStack->index()));
        nIdx = pStack->index();
    }
    // ---- 缺口 6：真实选字段弹框（QTimer 在弹框开着时取走候选并点确定）----
    {
        pT->setCurrentCell(1, kRuleColName);
        setCell(pT, 1, kRuleColExpr, QStringLiteral("1 + "));   // 20261111 ZJH 残缺的（插进引用才完整）
        pump(60);
        if (pExpr) pExpr->setCursorPosition(static_cast<int>(pExpr->text().size()));
        QStringList* plstRefs = new QStringList();   // 20261111 ZJH 弹框里列出的全部「节点.字段」（弹框一关就没了，先拷出来）
        bool* pbDialogSeen = new bool(false);        // 20261111 ZJH 看见弹框了
        QTimer::singleShot(400, [plstRefs, pbDialogSeen] {
            auto* pDlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());   // 20261111 ZJH 此刻的模态弹框
            if (!pDlg) return;
            *pbDialogSeen = true;
            auto* pTree = pDlg->findChild<QTreeWidget*>();   // 20261111 ZJH 候选树
            QTreeWidgetItem* pPick = nullptr;                // 20261111 ZJH 要点的那一行（卡尺.value）
            QTreeWidgetItemIterator it(pTree);
            while (*it) {   // 20261111 ZJH 逐行收引用
                const QString strRef = (*it)->data(0, Qt::UserRole).toString();
                if (!strRef.isEmpty()) plstRefs->push_back(strRef);
                if (strRef == QStringLiteral("卡尺.value")) pPick = *it;
                ++it;
            }
            if (pPick) pTree->setCurrentItem(pPick);
            pDlg->accept();   // 20261111 ZJH 点确定
        });
        QPushButton* pPickBtn = buttonOf(pPage, QStringLiteral("插入字段…"));
        expect(pPickBtn && pPickBtn->isEnabled(), "the insert-field button is enabled");
        if (pPickBtn) pPickBtn->click();   // 20261111 ZJH 真实 pickFn：弹框（模态，QTimer 收）
        pump(100);
        expect(*pbDialogSeen, "gap 6: the real picker dialog was shown");
        QStringList lstWant;   // 20261111 ZJH 期望：控制器给的候选
        for (const FieldCand& c : pEd->rulesPickCandidates()) lstWant << c.strNode + QLatin1Char('.') + c.strField;
        expect(!plstRefs->isEmpty() && *plstRefs == lstWant, "gap 6: the dialog lists exactly rulesPickCandidates()", plstRefs->join(QLatin1Char(',')) + QStringLiteral(" | ") + lstWant.join(QLatin1Char(',')));
        bool bOnlyUpstream = true;   // 20261111 ZJH 只含上游（卡尺、图像源），没有形状匹配 / 别的计算
        for (const QString& strRef : *plstRefs) bOnlyUpstream = bOnlyUpstream && (strRef.startsWith(QStringLiteral("卡尺.")) || strRef.startsWith(QStringLiteral("图像源.")));
        expect(bOnlyUpstream, "gap 6: only upstream tools are offered", plstRefs->join(QLatin1Char(',')));
        expect(planRows(pRig, kSt1, kCalc).value(1).strExpr == QStringLiteral("1 + {卡尺.value}"), "gap 6: the picked reference is written", planRows(pRig, kSt1, kCalc).value(1).strExpr);
    }
    // ---- 缺口 7：限值总表真实路径的后半段——总表直写方案（RunWindow::setWriteRuleFn 同款：setRuleLimits 改原文 + Solution::setParam），再发 paramCommitted，
    // main.cpp 接到编辑器的 onExternalParamCommitted → refreshWorkspace → 规则表跟上。（LimitSheetPanel 本身在运行画面里、子进程里不搭；这里钉「方案被总表改了 → 表跟上」这条链）----
    {
        QString strLimited, strLimErr;   // 20261111 ZJH 改过限值的规则原文、失败原因
        const QString strPlanNow = pRig->liveParam(kSt1, kCalc, QStringLiteral("rules"));   // 20261111 ZJH 方案里此刻的规则
        expect(setRuleLimits(strPlanNow, QStringLiteral("两倍"), 11.0, 22.0, &strLimited, &strLimErr), "gap 7: setRuleLimits builds the limit-sheet write", strLimErr);
        QStringList lstFixes;   // 20261111 ZJH 写入时被修正的项
        expect(pRig->sol.setParam(kSt1, kCalc, QStringLiteral("rules"), strLimited, pRig->registry, &strLimErr, &lstFixes), "gap 7: the limit sheet writes the solution directly", strLimErr);
        pEd->onExternalParamCommitted(kSt1, kCalc, QStringLiteral("rules"));   // 20261111 ZJH main.cpp 把 RunWindow::paramCommitted 接到这里
        pump(150);
        expect(cell(pT, 0, kRuleColMin) == QStringLiteral("11") && cell(pT, 0, kRuleColMax) == QStringLiteral("22"), "gap 7: the table follows a limit-sheet write", cell(pT, 0, kRuleColMin) + QLatin1Char('/') + cell(pT, 0, kRuleColMax));
        nIdx = pStack->index();   // 20261111 ZJH 总表直写不进编辑器的撤销栈（它登记在方案会话里）：重新取基准
    }
    // ---- 缺口 5：改名 / 删除 / 换工位，表与试算键跟上 ----
    {
        const QString strNew = QStringLiteral("计算改名");
        QString strErr;
        auto* pCanvas = qobject_cast<FlowCanvas*>(pEd->canvasWidget());   // 20261111 ZJH 画布
        expect(pCanvas != nullptr, "canvas found");
        QTimer::singleShot(300, [strNew] {   // 20261111 ZJH 改名弹框开着时填新名、点确定
            if (auto* pInput = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) { pInput->setTextValue(strNew); pInput->accept(); }
        });
        if (pCanvas) pCanvas->renameNodeInteractive(kCalc);   // 20261111 ZJH 与 F2 / 右键「重命名」同一条路（模型改名 + 进撤销栈 + 画布搬家）
        pump(200);
        expect(pRig->sol.station(kSt1)->flow.node(strNew) != nullptr || pEd->draftModel().flow().node(strNew) != nullptr, "gap 5: the node was renamed", strErr);
        pEd->focusNode(kSt1, strNew);
        pump(200);
        expect(pEd->currentNode() == strNew && pEd->rulesPickCandidates().size() > 0, "gap 5: after the rename the table follows the new name");
        injectCalcItemsNamed(pRunner, strNew, {checkItemOf(QStringLiteral("两倍"), 3.0, true)});
        pump(200);
        expect(cell(pT, 0, kRuleColValue) == QStringLiteral("3") && cell(pT, 0, kRuleColVerdict) == QStringLiteral("OK"), "gap 5: the trial key follows the new name",
               cell(pT, 0, kRuleColValue) + QLatin1Char('/') + cell(pT, 0, kRuleColVerdict));
        const int nIdxR = pStack->index();
        setCell(pT, 0, kRuleColMax, QStringLiteral("77"));
        pump(100);
        expect(planRows(pRig, kSt1, strNew).value(0).strMax == QStringLiteral("77") && pStack->index() == nIdxR + 1, "gap 5: an edit after the rename goes to the new name");
        QString strWhy;
        expect(pEd->deleteNodes({strNew}, &strWhy), "gap 5: delete the calc node", strWhy);
        pump(200);
        expect(!pWs->typePanelShown(QStringLiteral("Calc")) && pEd->rulesPickCandidates().isEmpty(), "gap 5: after the delete the rules panel is hidden and points at nothing");
        // 20261111 ZJH 换工位：S2 的计算有它自己的规则；S1 的不受影响；试算栏不带 S1 的值
        pEd->openStation(QStringLiteral("S2"));
        pump(150);
        pEd->focusNode(QStringLiteral("S2"), kCalc);
        pump(200);
        expect(pWs->typePanelShown(QStringLiteral("Calc")) && cell(pT, 0, kRuleColName) == QStringLiteral("二站"), "gap 5: another station: the table shows its calc rules", cell(pT, 0, kRuleColName));
        expect(cell(pT, 0, kRuleColVerdict) == QStringLiteral("—"), "gap 5: another station: no trial verdict carried over", cell(pT, 0, kRuleColVerdict));
        const QString strS1Plan = pRig->liveParam(kSt1, QStringLiteral("计算2"), QStringLiteral("rules"));
        setCell(pT, 0, kRuleColMax, QStringLiteral("5"));
        pump(100);
        expect(pRig->liveParam(QStringLiteral("S2"), kCalc, QStringLiteral("rules")).contains(QStringLiteral("\"max\"")) && pRig->liveParam(kSt1, QStringLiteral("计算2"), QStringLiteral("rules")) == strS1Plan,
               "gap 5: an edit on S2 goes to S2 only");
    }
    return g_nFails == 0 ? 0 : 1;
}

}  // namespace

// 20261111 ZJH 子进程入口（TestMain 见到 --calcrules-ui-child 就调它，不进 doctest）。argv[2] = 场景，argv[3] = 根目录
int runCalcRulesUiChild(int argc, char** argv) {
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif
    if (argc < 4) return 90;   // 20261111 ZJH 参数不够
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("QuartzCalcRulesUiChildTest"));   // 20261111 ZJH 设置写到别处
    QCoreApplication::setApplicationName(QStringLiteral("QuartzCalcRulesUiChildTest"));
    const QString strScenario = QString::fromLocal8Bit(argv[2]);   // 20261111 ZJH 场景名
    const QString strRoot = QString::fromLocal8Bit(argv[3]);       // 20261111 ZJH 临时根目录
    QSettings::setDefaultFormat(QSettings::IniFormat);             // 20261111 ZJH 设置一律写临时目录（不碰用户注册表）
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, strRoot + QStringLiteral("/settings"));
    quartz::foundation::Paths::setRoot(strRoot);                   // 20261111 ZJH 日志 / 审计落临时根
    quartz::foundation::LoggerConfig logCfg;
    logCfg.strDir = strRoot + QStringLiteral("/logs");
    quartz::foundation::Logger::instance().start(logCfg);
    int nRc = 91;   // 20261111 ZJH 没认得场景
    if (strScenario == QStringLiteral("calcrules")) nRc = scenarioCalcRules(strRoot);
    else if (strScenario == QStringLiteral("calcplaces")) nRc = scenarioCalcPlaces(strRoot);
    else if (strScenario == QStringLiteral("calcauto")) nRc = scenarioCalcAuto(strRoot);   // 20261111 ZJH 评审 I1
    else if (strScenario == QStringLiteral("calcswitch")) nRc = scenarioCalcSwitch(strRoot);   // 20261111 ZJH 评审 I2、建议 4
    else if (strScenario == QStringLiteral("calcreject")) nRc = scenarioCalcReject(strRoot);   // 20261111 ZJH 评审 I3、建议 2、建议 8
    else if (strScenario == QStringLiteral("calcuser")) nRc = scenarioCalcUser(strRoot);   // 20261111 ZJH 评审 缺口 4、5、6
    else std::printf("FAIL unknown scenario\n");
    quartz::test::uiChildFinish(nRc, argv[2]);   // 20261111 ZJH 打结论行、直接终止本进程
}

namespace {
// 20261111 ZJH 父进程：起子进程跑一个场景
int runCalcUiChildProcess(const QString& strScenario, QString* pOut) {
    return quartz::test::runUiChildProcess(QStringLiteral("--calcrules-ui-child"), strScenario, pOut);   // 20261111 ZJH 子进程退出码或 kUiChild* 负码
}
}  // namespace

TEST_CASE("S1 calc rules in the workspace: a calc tool shows the rules table in the image slot (others hide it, the image source keeps its cards); an edit writes one undo step, undo / redo carry the table; a bad row writes nothing until fixed; insert-field, trial cells, raw mode, external changes and unrelated refreshes behave like the old node setup window") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runCalcUiChildProcess(QStringLiteral("calcrules"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS calcrules")));   // 20261111 ZJH 结论行
}

TEST_CASE("S1 calc rules places: everywhere a calc tool can be selected (inspection layout, classic layout, alignment position station) the rules table is in the workspace; the assembly trunk and a group have no table; S5: the workspace has no More settings entry anywhere (the node setup window is gone)") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runCalcUiChildProcess(QStringLiteral("calcplaces"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS calcplaces")));   // 20261111 ZJH 结论行
}

TEST_CASE("S1 review I1: with the improve-on-change switch on, editing a calc rule reruns, undo queues a catch-up run, and the trial cells never show the old verdict as current") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runCalcUiChildProcess(QStringLiteral("calcauto"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS calcauto")));
}

TEST_CASE("S1 review I2: an open rules editor commits to the old node when the selection changes (another calc tool, a non-calc tool, a predecessor card double-click, the expression box); a bad row on leaving is announced") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runCalcUiChildProcess(QStringLiteral("calcswitch"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS calcswitch")));
}

TEST_CASE("S1 review I3: a refused write (no permission, locked param, reference gate with write-anyway, production state) leaves the solution and undo stack alone, keeps the row pending with the reason; the table is read-only while it cannot be written") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runCalcUiChildProcess(QStringLiteral("calcreject"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS calcreject")));
}

TEST_CASE("S1 review gaps 4-6: real user paths (expression box Enter, level drop-down, add / delete / move) are one undo step each and two quick edits stay two; rename / delete / switching station keep the table and trial keys right; the real picker dialog lists exactly the upstream candidates") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runCalcUiChildProcess(QStringLiteral("calcuser"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS calcuser")));
}
