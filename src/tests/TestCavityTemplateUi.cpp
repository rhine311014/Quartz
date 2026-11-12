// 20261111 ZJH S2（节点设置窗口整窗退役，第二段）：分穴（穴位）搬进主界面模板页的界面用例。
// 同 TestCalcRulesPanelUi 的做法：本测试进程只有 QCoreApplication，界面在子进程里跑（自己这个 exe 带 --cavity-ui-child <场景> <根目录>，
// TestMain 拦下、不进 doctest）；子进程 offscreen、设置与日志一律写临时根目录、工程师登录、uiChildFinish 直接终止本进程收尾；父进程只看退出码与输出。
// 用例都走用户路径：点穴位部件上的按钮、改表格里的格子、拨容差框、点「从文件打开…」翻图——不直接调内部函数（个别「会话收到动作也不起试跑」的断言除外）。
// 图用真 HALCON 的灰度匹配（内存里按参考图训，不落盘）真跑；模板页接真评估器（LocalTemplateEvaluator）：大图上的穴位圈与核对结论都由评估出。
// 20261111 ZJH S2 评审修：断言文案带编号——I1..I9 = 评审「重要」1..9，G1..G12 = 评审「用例缺」1..12（红证据按编号拆）。
//
// 场景：
//   cavshow  三种匹配的条目露出穴位区、训练集类的不露；没有穴位默认收起、有穴位默认展开；开关可点
//   cavteach 当前图 / 参考图示教（一步撤销、重做）、圈数正好等于穴数并跟着换图 / 撤销走、核对结论（缺穴 / 多穴 / 满盘）
//   cavmerge 补新穴（原编号不乱）、归位（模型改过后穴位跟着件走）
//   cavedit  表格改一格 / 删一行 / 手填加一穴 / 清空 / 重新编号 / 改容差各自一步可撤销；外部改穴位后表格跟上；换条目再回来不丢；换方案后清空
//   cavperm  没权限时示教 / 表格 / 容差都不写且格子退回；权限框里节点被删
//   cavrace  示教中换条目 / 撤销被拦 / 模型被改 / 析构控制器
//   cavsrc   图像来源不是调机图、没有图、一个件都没找到、读不出参考图、逐个检测区内、多图像源第二路
//   cavprod  生产精简态不露、不起会话试跑
//   cavtol   评估在途连拨容差不报红、最终值对、1 s 内合并成一步
//   cavcomm  示教那一轮上游的发送结果被拦截记录、不真发
//   cavgone  （20261111 ZJH S5 评审 S2）节点改名 / 删除之后穴位区不悬空：改名后条目与穴位表跟到新名；删除后穴位区藏起、会话不碰已没有的节点、别的条目照常示教
#include <doctest/doctest.h>

#include "AppSettings.h"         // 设置写临时目录
#include "BuiltinTools.h"        // 内置流程工具（与组合根同口径）
#include "CavityPage.h"          // 被测：穴位部件（用例点它的按钮）
#include "CavitySession.h"       // 会话：用例读「空闲」
#include "CavityTeach.h"         // 穴位 JSON 的解析、结论文案（与窗口同一批函数）
#include "DisplayPack.h"         // 视图上画的显示包（读叠加）
#include "HalconView.h"          // 模板页的大图视图（读叠加）
#include "Logger.h"              // 子进程日志写临时目录
#include "Paths.h"               // 子进程根目录
#include "PermGuard.h"           // 工程师登录
#include "PluginHost.h"          // 插件注册表
#include "PreviewStrip.h"        // 模板页的预览条
#include "SetupImage.h"          // 调机图（钩子交回）
#include "Solution.h"            // 内存方案
#include "TemplateEval.h"        // 真评估器与评估作业
#include "Theme.h"               // 截图要套上全局样式表
#include "TemplatePage.h"        // 被测：模板页
#include "TemplatePageController.h"   // 被测：模板页控制器
#include "ToolRegistry.h"        // 注册表
#include "TrialComm.h"           // 记录型校验件（通信拦截）
#include "UndoSession.h"         // 方案会话的撤销栈

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTimer>
#include <QScrollBar>
#include <QWheelEvent>
#include <QUndoStack>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <thread>

#ifdef _WIN32
#include <crtdbg.h>    // Debug CRT 的报告方式（断言不弹框）
#include <windows.h>   // SetErrorMode：崩溃不弹 WER 对话框
#endif
#include "UiChildSupport.h"   // 子进程收尾与父进程两段等待

using namespace quartz::ui;
namespace qv = quartz::vision;

namespace {

constexpr const char* kSt = "S2";   // 20261111 ZJH 工位名（ASCII：命令行与日志里好认）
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
    QElapsedTimer t;      // 20261111 ZJH 计时
    t.start();            // 20261111 ZJH 开始
    while (t.elapsed() < nMs) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);   // 20261111 ZJH 转事件循环
}

// 20261111 ZJH 一直转事件循环直到条件成立（最多 nMs 毫秒）；交回成没成
bool waitFor(const std::function<bool()>& fn, int nMs = 20000) {
    QElapsedTimer t;      // 20261111 ZJH 计时
    t.start();            // 20261111 ZJH 开始
    while (t.elapsed() < nMs) {   // 20261111 ZJH 没到时限
        if (fn()) return true;    // 20261111 ZJH 成立了
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);   // 20261111 ZJH 转事件循环
    }
    return fn();   // 20261111 ZJH 时限到了再看一眼
}

// 20261111 ZJH 造一个节点
qv::FlowNode mk(const QString& strName, const QString& strType) {
    qv::FlowNode n;          // 20261111 ZJH 新节点
    n.strName = strName;     // 20261111 ZJH 名字
    n.strType = strType;     // 20261111 ZJH 类型
    return n;                // 20261111 ZJH 交回
}

// 20261111 ZJH 料盘图（同 TestLocalFlowRunner 的夹具）：左边一个 L 形定位标，右边一行 nParts 个件，件距 240；整体平移 (dRow, dCol)
HalconCpp::HImage trayImage(double dRow, double dCol, int nParts = 3) {
    HalconCpp::HImage img;                           // 20261111 ZJH 图
    img.GenImageConst("byte", 1100, 300);            // 20261111 ZJH 1100 × 300 的空图
    img = img.ScaleImage(0.0, 90.0);                 // 20261111 ZJH 底色 90
    HalconCpp::HRegion lv; lv.GenRectangle1(60.0 + dRow, 20.0 + dCol, 200.0 + dRow, 40.0 + dCol);    // 20261111 ZJH L 的竖
    HalconCpp::HRegion lh; lh.GenRectangle1(180.0 + dRow, 20.0 + dCol, 200.0 + dRow, 120.0 + dCol);   // 20261111 ZJH L 的横
    img = img.PaintRegion(lv, 220.0, "fill");        // 20261111 ZJH 画 L 的竖
    img = img.PaintRegion(lh, 220.0, "fill");        // 20261111 ZJH 画 L 的横
    for (int k = 0; k < nParts; ++k) {               // 20261111 ZJH 从左往右放前 nParts 个件
        const double r = dRow, c = dCol + 200.0 + 240.0 * k;   // 20261111 ZJH 第 k 个件的偏移
        HalconCpp::HRegion rect; rect.GenRectangle1(90.0 + r, 80.0 + c, 150.0 + r, 160.0 + c);   // 20261111 ZJH 件的主体
        HalconCpp::HRegion bar;  bar.GenRectangle1(112.0 + r, 95.0 + c, 118.0 + r, 145.0 + c);    // 20261111 ZJH 件上的横条
        HalconCpp::HRegion dot;  dot.GenCircle(75.0 + r, 150.0 + c, 8.0);                         // 20261111 ZJH 件上的圆点（让件不对称）
        img = img.PaintRegion(rect, 200.0, "fill");  // 20261111 ZJH 画主体
        img = img.PaintRegion(bar, 50.0, "fill");    // 20261111 ZJH 画横条
        img = img.PaintRegion(dot, 30.0, "fill");    // 20261111 ZJH 画圆点
    }
    return img.GaussFilter(3);   // 20261111 ZJH 柔一下边（匹配更稳）
}

// 20261111 ZJH 模型框
QVariantMap roiBox(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }

// 20261111 ZJH 记录型校验件：与产线校验件同一个接口，只数「发字节」被拦了几次（通信拦截用例读）
class RecDryRun final : public ICommDryRun {
public:
    bool hasChannel(const QString& strChannel, QString* pErr) const override {
        if (strChannel == QLatin1String("plc1")) return true;   // 20261111 ZJH 本方案只有这一条
        if (pErr) *pErr = QStringLiteral("通道 %1 不存在").arg(strChannel);
        return false;
    }
    bool liveCapable(const QString&, QString* pWhyNot) const override { if (pWhyNot) *pWhyNot = QStringLiteral("试跑只拦截"); return false; }
    bool checkWrite(const QString&, int, const QVector<quint16>&, QString*) override { ++nWrite; return true; }
    bool checkSend(const QString&, const QByteArray& data, QByteArray* pWire, QString*) override {
        ++nSend;                       // 20261111 ZJH 记一次
        if (pWire) *pWire = data;      // 20261111 ZJH 上线字节原样
        return true;
    }
    bool checkRead(const QString&, int, int, QString*) override { return true; }
    int nSend = 0;    // 20261111 ZJH 被拦的「发字节」次数
    int nWrite = 0;   // 20261111 ZJH 被拦的「写字」次数
};

// 20261111 ZJH 评估器外包一层：每次评估前多睡一会（用例造「评估在途」的窗口）；其余照真评估器
class DelayEvaluator final : public ITemplateEvaluator {
public:
    DelayEvaluator(const qv::ToolRegistry& registry, std::shared_ptr<std::atomic<int>> pDelay) : m_real(registry), m_pDelay(std::move(pDelay)) {}
    EvalOutcome evaluate(const EvalTarget& target, const HalconCpp::HImage& hoImage) override {
        if (m_pDelay && m_pDelay->load() > 0) std::this_thread::sleep_for(std::chrono::milliseconds(m_pDelay->load()));   // 20261111 ZJH 多睡
        return m_real.evaluate(target, hoImage);   // 20261111 ZJH 真评估
    }
private:
    LocalTemplateEvaluator m_real;                 // 20261111 ZJH 真评估器
    std::shared_ptr<std::atomic<int>> m_pDelay;    // 20261111 ZJH 多睡的毫秒数（用例改）
};

// 20261111 ZJH 方案里工位的布局（每个场景挑一种）
enum class Layout { Plain, Kinds, Multi, Region, Comm };

// 20261111 ZJH 子进程的被测环境：注册表、方案、撤销栈、模板页控制器与页面
struct CavRig {
    qv::ToolRegistry registry;                     // 20261111 ZJH 插件注册表
    qv::Solution sol;                              // 20261111 ZJH 内存方案
    std::unique_ptr<UndoSession> pUndo;            // 20261111 ZJH 方案会话的撤销栈
    TemplatePageController* pCtl = nullptr;        // 20261111 ZJH 控制器（故意不释放）
    TemplatePage* pPage = nullptr;                 // 20261111 ZJH 页面（故意不释放）
    HalconCpp::HImage hoPinned;                    // 20261111 ZJH 钉住的调机图（场景改它 / 点「从文件打开…」翻图 = 换调机图）
    QString strRef;                                // 20261111 ZJH 参考图文件
    QString strRoot;                               // 20261111 ZJH 临时根目录
    bool bPermit = true;                           // 20261111 ZJH 改参数权限（假 = 没权限）
    std::function<void()> fnOnPermit;              // 20261111 ZJH 权限钩子被问到时顺手做的事（用例造「权限框里方案变了」）
    QHash<QString, quartz::abi::FramePtr> mapPins;   // 20261111 ZJH 第二个起的文件来源图像源各钉的帧（fnPinFrames 交回）
    std::shared_ptr<RecDryRun> pDry = std::make_shared<RecDryRun>();   // 20261111 ZJH 记录型校验件
    QString strNextFile;                           // 20261111 ZJH 「从文件打开…」选的图
    int nFlip = 0;                                 // 20261111 ZJH 翻了几次图（文件名用）
    std::shared_ptr<std::atomic<int>> pEvalDelay = std::make_shared<std::atomic<int>>(0);   // 20261111 ZJH 评估多睡几毫秒（造「评估在途」的窗口）

    // 20261111 ZJH 搭环境
    bool setUp(const QString& strRootDir, Layout layout) {
        strRoot = strRootDir;   // 20261111 ZJH 记下根目录
        qv::PluginHost host;    // 20261111 ZJH 插件宿主
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);   // 20261111 ZJH 真插件
        QString strBuiltinErr;  // 20261111 ZJH 内置工具注册的失败原因
        qv::registerBuiltinFlowTools(registry, &strBuiltinErr);   // 20261111 ZJH 内置流程工具
        strRef = strRoot + QStringLiteral("/ref.png");            // 20261111 ZJH 参考图：满盘三个件、不平移
        trayImage(0.0, 0.0).WriteImage("png", 0, strRef.toStdString().c_str());
        hoPinned = trayImage(0.0, 0.0);   // 20261111 ZJH 缺省调机图 = 参考图那张
        qv::StationDef st;   // 20261111 ZJH 检测工位
        st.strName = QString::fromLatin1(kSt);
        st.strExecutor = QStringLiteral("local");   // 20261111 ZJH 本机执行
        const auto fnSource = [this, &st](const QString& strName, const QString& strKind) {   // 20261111 ZJH 一个图像源
            qv::FlowNode src = mk(strName, QStringLiteral("ImageSource"));
            src.params.set(QStringLiteral("source"), strKind);
            if (strKind == QLatin1String("file")) src.params.set(QStringLiteral("imageFile"), strRef);   // 20261111 ZJH 文件来源指向参考图（满盘三个件）
            st.flow.nodes << src;
        };
        // 20261111 ZJH 灰度匹配一个：参考图 + 模型框 + 图从 strFrom 来
        const auto fnNcc = [this, &st](const QString& strName, const QString& strFrom) {
            qv::FlowNode n = mk(strName, QStringLiteral("NccMatch"));
            n.params.set(QStringLiteral("refImage"), strRef);
            n.params.set(QStringLiteral("modelRoi"), roiBox(60.0, 260.0, 170.0, 380.0));   // 20261111 ZJH 框第 0 个件：模型中心 (115, 320)
            n.params.set(QStringLiteral("numMatches"), 1);
            n.params.set(QStringLiteral("imageFrom"), strFrom + QStringLiteral(".image"));
            st.flow.nodes << n;
            st.flow.edges << qv::FlowEdge{strFrom, strName};
        };
        if (layout == Layout::Kinds) {   // 20261111 ZJH 四种工具（只看穴位区露不露）
            fnSource(QStringLiteral("源"), QStringLiteral("camera"));
            st.flow.nodes << mk(QStringLiteral("形状"), QStringLiteral("ShapeMatch")) << mk(QStringLiteral("形变"), QStringLiteral("DeformableMatch"))
                          << mk(QStringLiteral("差分"), QStringLiteral("VariationCompare"));
            st.flow.edges << qv::FlowEdge{QStringLiteral("源"), QStringLiteral("形状")} << qv::FlowEdge{QStringLiteral("源"), QStringLiteral("形变")}
                          << qv::FlowEdge{QStringLiteral("源"), QStringLiteral("差分")};
            fnNcc(QStringLiteral("灰度"), QStringLiteral("源"));
        } else if (layout == Layout::Multi) {   // 20261111 ZJH 两个文件来源图像源，各接一个灰度匹配
            fnSource(QStringLiteral("源A"), QStringLiteral("file"));
            fnSource(QStringLiteral("源B"), QStringLiteral("file"));
            fnNcc(QStringLiteral("找件"), QStringLiteral("源A"));
            fnNcc(QStringLiteral("找件B"), QStringLiteral("源B"));
        } else if (layout == Layout::Region) {   // 20261111 ZJH 找件（逐个检测的源）→ 区内（搜索区跟基准的灰度匹配）
            fnSource(QStringLiteral("源"), QStringLiteral("camera"));
            fnNcc(QStringLiteral("找件"), QStringLiteral("源"));
            st.flow.nodes[1].params.set(QStringLiteral("perInstance"), true);   // 20261111 ZJH 打开逐个检测
            fnNcc(QStringLiteral("区内"), QStringLiteral("源"));
            qv::FlowNode* pIn = &st.flow.nodes.last();   // 20261111 ZJH 区内节点
            pIn->params.set(QStringLiteral("searchMode"), QStringLiteral("roi"));   // 20261111 ZJH 搜索区跟基准 = 读基准 = 进区
            pIn->params.set(QStringLiteral("searchRoi"), roiBox(0.0, 0.0, 300.0, 1100.0));
            st.flow.edges.removeLast();   // 20261111 ZJH 区内只接在「找件」后面（首前驱 = 找件，输入基准发出者才是它）
            st.flow.edges << qv::FlowEdge{QStringLiteral("找件"), QStringLiteral("区内")};   // 20261111 ZJH 区内在源下游
        } else if (layout == Layout::Comm) {   // 20261111 ZJH 源 → 发送结果（上游的输出节点）、源 → 找件
            fnSource(QStringLiteral("源"), QStringLiteral("camera"));
            qv::FlowNode send = mk(QStringLiteral("发送"), QStringLiteral("SendResult"));
            send.params.set(QStringLiteral("channel"), QStringLiteral("plc1"));
            send.params.set(QStringLiteral("template"), QStringLiteral("R,{station}"));
            st.flow.nodes << send;
            st.flow.edges << qv::FlowEdge{QStringLiteral("源"), QStringLiteral("发送")};
            fnNcc(QStringLiteral("找件"), QStringLiteral("源"));
        } else {   // 20261111 ZJH Plain：两个灰度匹配
            fnSource(QStringLiteral("源"), QStringLiteral("camera"));
            fnNcc(QStringLiteral("找件"), QStringLiteral("源"));
            fnNcc(QStringLiteral("找件B"), QStringLiteral("源"));
        }
        sol.stations.push_back(st);   // 20261111 ZJH 进方案
        PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261111 ZJH 工程师（改参数）
        TemplatePageHooks h;   // 20261111 ZJH 控制器的钩子
        h.fnRecentImages = [](const QString&, int, bool) { return RecentSamples(); };   // 20261111 ZJH 没有生产图
        h.fnPermitEdit = [this] { if (fnOnPermit) fnOnPermit(); return bPermit; };
        h.fnUser = [] { return QStringLiteral("uichild"); };
        h.strRecipesDir = strRoot;
        h.fnSetupImage = [this](const QString&) {   // 20261111 ZJH 工位的调机图：钉住的那张
            SetupImage si;
            if (!hoPinned.IsInitialized()) return si;   // 20261111 ZJH 没有图
            auto pFrame = std::make_shared<quartz::abi::Frame>();
            pFrame->hoImage = hoPinned;
            si.pFrame = pFrame;
            si.eOrigin = SetupImageOrigin::Pinned;
            si.bStable = true;
            si.strLabel = QStringLiteral("调机图");
            return si;
        };
        h.fnPickImageFile = [this](const QString&) { return strNextFile; };   // 20261111 ZJH 「从文件打开…」选的那张
        h.fnPinSetupImage = [this](const QString&, const QString& strFile, QString*) {   // 20261111 ZJH 换工位的调机图：读盘上那张
            HalconCpp::HImage img;
            img.ReadImage(strFile.toStdString().c_str());
            hoPinned = img;
            return true;
        };
        h.fnPinFrames = [this](const QString&, const qv::Flow&) { return mapPins; };   // 20261111 ZJH 第二路起各自钉的帧
        h.fnTrialDryRun = [this] { return std::shared_ptr<ICommDryRun>(pDry); };      // 20261111 ZJH 记录型校验件
        h.fnMakeEvaluator = [this] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<DelayEvaluator>(registry, pEvalDelay)); };   // 20261111 ZJH 真评估器
        pCtl = new TemplatePageController(sol, registry, h);   // 20261111 ZJH 故意不释放
        pUndo = std::make_unique<UndoSession>(sol);            // 20261111 ZJH 方案会话
        pCtl->setUndoSession(pUndo.get(), [] { return true; });
        pPage = new TemplatePage(pCtl);                        // 20261111 ZJH 页面
        pPage->resize(1280, 820);
        pPage->show();
        pCtl->setPreferSetupImage(true);   // 20261111 ZJH 就地做时选中先看调机图
        pCtl->refresh();                   // 20261111 ZJH 列清单
        pPage->activate();
        pump(100);
        return !pCtl->entries().vecEntries.isEmpty();
    }
    // 20261111 ZJH 选中某节点的条目（与点清单同一条路：控制器 select）
    bool selectNode(const QString& strNode) {
        for (const TemplateEntry& e : pCtl->entries().vecEntries) {   // 20261111 ZJH 找这个节点的条目
            if (e.strNode == strNode) {
                const bool bOk = pCtl->select(e.key());   // 20261111 ZJH 选中
                pump(250);                                // 20261111 ZJH 让右栏重建一轮
                return bOk;
            }
        }
        return false;   // 20261111 ZJH 没有这个节点的条目
    }
    // 20261111 ZJH 方案里某节点某参数（没有 = 占位串）
    QString param(const QString& strNode, const QString& strKey) const {
        const qv::StationDef* pDef = sol.station(QString::fromLatin1(kSt));   // 20261111 ZJH 工位
        const qv::FlowNode* p = pDef ? pDef->flow.node(strNode) : nullptr;    // 20261111 ZJH 节点
        return p ? p->params.value(strKey).toString() : QStringLiteral("<no node>");
    }
    // 20261111 ZJH 方案里某节点的穴位
    QVector<CavityPt> cavities(const QString& strNode) const { return parseCavityJson(param(strNode, QStringLiteral("cavities"))); }
    // 20261111 ZJH 撤销栈此刻的位置（数「多一步」）
    int undoIndex() const { return pUndo->stack()->index(); }
};

// 20261111 ZJH 页面里的穴位部件
CavityPage* cavPageOf(TemplatePage* pPage) { return pPage ? pPage->findChild<CavityPage*>() : nullptr; }

// 20261111 ZJH 右栏的穴位区容器与开合开关
QWidget* cavBoxOf(TemplatePage* pPage) { return pPage ? pPage->findChild<QWidget*>(QStringLiteral("tplCavityBox")) : nullptr; }
QPushButton* cavToggleOf(TemplatePage* pPage) { return pPage ? pPage->findChild<QPushButton*>(QStringLiteral("tplCavityToggle")) : nullptr; }

// 20261111 ZJH 部件里按字找按钮
QPushButton* buttonOf(QWidget* pParent, const QString& strText) {
    if (!pParent) return nullptr;   // 20261111 ZJH 没有部件
    for (QPushButton* pBtn : pParent->findChildren<QPushButton*>()) {   // 20261111 ZJH 逐个按钮
        if (pBtn->text() == strText) return pBtn;                        // 20261111 ZJH 字对上
    }
    return nullptr;   // 20261111 ZJH 没有
}

// 20261111 ZJH 点按钮（用户路径）：按钮在、可点才点；交回点了没有
bool clickButton(QWidget* pParent, const QString& strText) {
    QPushButton* pBtn = buttonOf(pParent, strText);   // 20261111 ZJH 找按钮
    if (!pBtn || !pBtn->isEnabled() || !pBtn->isVisibleTo(pParent)) return false;   // 20261111 ZJH 没有 / 灰着 / 藏着：点不了
    pBtn->click();    // 20261111 ZJH 点
    return true;      // 20261111 ZJH 点了
}

// 20261111 ZJH 穴位区此刻展开着（部件露着）
bool cavOpen(CavRig* pRig) {
    CavityPage* pCav = cavPageOf(pRig->pPage);   // 20261111 ZJH 部件
    QWidget* pBox = cavBoxOf(pRig->pPage);       // 20261111 ZJH 容器
    return pCav && pBox && pBox->isVisibleTo(pRig->pPage) && pCav->isVisibleTo(pBox);
}

// 20261111 ZJH 把穴位区展开（没展开就点开关，用户路径）
bool expandCav(CavRig* pRig) {
    if (!cavOpen(pRig)) {   // 20261111 ZJH 还没展开
        QPushButton* pToggle = cavToggleOf(pRig->pPage);   // 20261111 ZJH 开关
        if (!pToggle || !pToggle->isVisibleTo(pRig->pPage)) return false;
        pToggle->click();   // 20261111 ZJH 点开
        pump(100);
    }
    return cavOpen(pRig);   // 20261111 ZJH 展开了没有
}

// 20261111 ZJH 评估与穴位会话都空闲（没有排着 / 在跑的）
bool evalIdle(CavRig* pRig) {
    return pRig->pCtl && pRig->pCtl->job() && !pRig->pCtl->job()->busy() && !pRig->pCtl->cavity()->busy();
}

// 20261111 ZJH 一步做完后让界面稳下来：转一会事件、等评估与会话空闲（评估可能接连排两三次）
void settle(CavRig* pRig) {
    pump(200);                                           // 20261111 ZJH 让排着的同步 / 评估先发出去
    waitFor([&] { return evalIdle(pRig); });             // 20261111 ZJH 等空闲
    pump(200);                                           // 20261111 ZJH 再转一会（回来的结果刷到界面）
    waitFor([&] { return evalIdle(pRig); });             // 20261111 ZJH 再确认空闲
}

// 20261111 ZJH 点「从文件打开…」换一张调机图（用户路径）：写盘 → 选中 → 评估重跑
bool flipTo(CavRig* pRig, const HalconCpp::HImage& img) {
    const QString strFile = pRig->strRoot + QStringLiteral("/flip%1.png").arg(++pRig->nFlip);   // 20261111 ZJH 这一张的文件
    img.WriteImage("png", 0, strFile.toStdString().c_str());
    pRig->strNextFile = strFile;   // 20261111 ZJH 选文件框交回它
    QPushButton* pBtn = pRig->pPage->openFileButton();   // 20261111 ZJH 「从文件打开…」
    if (!pBtn || !pBtn->isEnabled()) return false;
    pBtn->click();    // 20261111 ZJH 点
    settle(pRig);     // 20261111 ZJH 换图后评估重跑
    return true;
}

// 20261111 ZJH 穴位部件里的表格
QTableWidget* tableOf(CavityPage* pCav) { return pCav ? pCav->findChild<QTableWidget*>() : nullptr; }

// 20261111 ZJH 表格里有没有这几个穴（逐行比，两位小数）
bool tableIs(CavityPage* pCav, const QVector<CavityPt>& vecWant) {
    QTableWidget* pT = tableOf(pCav);   // 20261111 ZJH 表格
    if (!pT || pT->rowCount() != vecWant.size()) return false;   // 20261111 ZJH 行数不对
    for (int i = 0; i < vecWant.size(); ++i) {   // 20261111 ZJH 逐行
        const QTableWidgetItem* pR = pT->item(i, 1);   // 20261111 ZJH 行坐标格
        const QTableWidgetItem* pC = pT->item(i, 2);   // 20261111 ZJH 列坐标格
        if (!pR || !pC || std::abs(pR->text().toDouble() - vecWant[i].dRow) > 0.02 || std::abs(pC->text().toDouble() - vecWant[i].dCol) > 0.02) return false;
    }
    return true;   // 20261111 ZJH 都对上
}

// 20261111 ZJH 列表里的穴与期望逐个相近（差不超过 dEps 像素）
bool closeTo(const QVector<CavityPt>& vecGot, const QVector<CavityPt>& vecWant, double dEps) {
    if (vecGot.size() != vecWant.size()) return false;   // 20261111 ZJH 个数不对
    for (int i = 0; i < vecGot.size(); ++i) {            // 20261111 ZJH 逐个
        if (std::abs(vecGot[i].dRow - vecWant[i].dRow) > dEps || std::abs(vecGot[i].dCol - vecWant[i].dCol) > dEps) return false;
    }
    return true;   // 20261111 ZJH 都相近
}

// 20261111 ZJH 部件里有没有一个标签是这句话（核对结论 / 提示行）
bool hasLabel(CavityPage* pCav, const QString& strText) {
    if (!pCav) return false;   // 20261111 ZJH 没有部件
    for (QLabel* pL : pCav->findChildren<QLabel*>()) {   // 20261111 ZJH 逐个标签
        if (pL->text() == strText) return true;           // 20261111 ZJH 字对上
    }
    return false;
}

// 20261111 ZJH 部件里有没有一个标签含这句话
bool hasLabelContaining(CavityPage* pCav, const QString& strPart) {
    if (!pCav) return false;   // 20261111 ZJH 没有部件
    for (QLabel* pL : pCav->findChildren<QLabel*>()) {   // 20261111 ZJH 逐个标签
        if (pL->text().contains(strPart)) return true;    // 20261111 ZJH 含这句
    }
    return false;
}

// 20261111 ZJH 部件上结果行（objectName cavityMessage）的字
QString messageOf(CavityPage* pCav) {
    QLabel* pL = pCav ? pCav->findChild<QLabel*>(QStringLiteral("cavityMessage")) : nullptr;   // 20261111 ZJH 结果行
    return pL ? pL->text() : QStringLiteral("<no label>");
}

// 20261111 ZJH 模板页大图此刻画的穴位圈个数（算子在穴位模式下每穴画一个圈，号码是文字）
int ringsOf(CavRig* pRig, const QString& strNode) {
    const auto pPack = pRig->pPage->strip()->view()->displayPack();   // 20261111 ZJH 此刻画的显示包
    if (!pPack) return 0;   // 20261111 ZJH 没有显示包
    int n = 0;              // 20261111 ZJH 圈的个数
    for (const quartz::abi::OverlayItem& it : pPack->overlays) {   // 20261111 ZJH 逐个图元
        if (it.strNode == strNode && it.kind == quartz::abi::OverlayKind::Circle) ++n;   // 20261111 ZJH 本节点的圈
    }
    return n;   // 20261111 ZJH 交回
}

// 20261111 ZJH 等大图上的圈数变成 nWant（评估回来才画）
bool waitRings(CavRig* pRig, const QString& strNode, int nWant) {
    return waitFor([&] { return ringsOf(pRig, strNode) == nWant; });
}

// 20261111 ZJH 设计之外的写：直接写方案参数（外部改 cavities），并让撤销栈认下这一笔（它是栈外写入）
bool externalSet(CavRig* pRig, const QString& strNode, const QString& strKey, const QVariant& value) {
    QString strErr;   // 20261111 ZJH 写不进的原因
    const bool bOk = pRig->sol.setParam(QString::fromLatin1(kSt), strNode, strKey, value, pRig->registry, &strErr);   // 20261111 ZJH 走正规写参入口
    pRig->pUndo->acknowledge();   // 20261111 ZJH 栈认下：不当「栈外改过」清栈
    return bOk;
}

// 20261111 ZJH 穴位部件上的三个数值框（手填行、手填列、容差；建部件时的顺序）
QList<QDoubleSpinBox*> spinsOf(CavityPage* pCav) { return pCav ? pCav->findChildren<QDoubleSpinBox*>() : QList<QDoubleSpinBox*>(); }

// ============================================================================
// 场景 cavshow
// ============================================================================
int scenarioCavShow(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放（收尾直接终止）
    expect(pRig->setUp(strRoot, Layout::Kinds), "rig set up (four tool kinds)");
    Theme::instance().apply(ThemeKind::Light);   // 20261111 ZJH 套上全局样式表
    // 20261111 ZJH 形变匹配先带上穴位（外部写），其余两个没有
    expect(externalSet(pRig, QStringLiteral("形变"), QStringLiteral("cavities"), QStringLiteral(R"js([{"r":100,"c":100},{"r":100,"c":300}])js")), "a: cavities written on the deformable node");
    pRig->pCtl->refresh();
    for (const char* szNode : {"形状", "灰度", "形变"}) {   // 20261111 ZJH 三种匹配：穴位区容器露出
        const QString strNode = QString::fromUtf8(szNode);   // 20261111 ZJH 节点名
        expect(pRig->selectNode(strNode), "a: entry selected", strNode);
        QWidget* pBox = cavBoxOf(pRig->pPage);   // 20261111 ZJH 容器
        expect(pBox != nullptr && pBox->isVisibleTo(pRig->pPage), "a: a match tool entry shows the cavity section", strNode);
        CavityPage* pCav = cavPageOf(pRig->pPage);   // 20261111 ZJH 穴位部件
        if (strNode == QStringLiteral("形变")) {   // 20261111 ZJH 有穴位：默认展开
            expect(pCav != nullptr && pBox != nullptr && pCav->isVisibleTo(pBox), "S4: with cavities taught the section is open by default");
        } else {   // 20261111 ZJH 没有穴位：默认收起，点开关展开、再点收起
            expect(pCav != nullptr && pBox != nullptr && !pCav->isVisibleTo(pBox), "S4: without cavities the section is collapsed by default", strNode);
            expect(expandCav(pRig), "S4: the toggle opens it", strNode);
            QPushButton* pToggle = cavToggleOf(pRig->pPage);   // 20261111 ZJH 开关
            if (pToggle) pToggle->click();
            pump(100);
            expect(!cavOpen(pRig), "S4: the toggle closes it again", strNode);
        }
    }
    // 20261111 ZJH 训练集类（差分比对）：规格里没有 cavities，不露
    expect(pRig->selectNode(QStringLiteral("差分")), "a: counter entry selected");
    QWidget* pBoxCounter = cavBoxOf(pRig->pPage);   // 20261111 ZJH 容器（有的话必须是藏着的）
    expect(pBoxCounter == nullptr || !pBoxCounter->isVisibleTo(pRig->pPage), "a: a non-match entry does not show the cavity section");
    expect(pRig->selectNode(QStringLiteral("灰度")), "a: back to a match entry");
    QWidget* pBoxBack = cavBoxOf(pRig->pPage);   // 20261111 ZJH 容器
    expect(pBoxBack != nullptr && pBoxBack->isVisibleTo(pRig->pPage), "a: back on a match tool the section shows again");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavteach
// ============================================================================
int scenarioCavTeach(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, Layout::Plain), "rig set up");
    Theme::instance().apply(ThemeKind::Light);   // 20261111 ZJH 套上全局样式表
    const QString strNode = QStringLiteral("找件");   // 20261111 ZJH 被测节点
    // 20261111 ZJH 调机图：只放两个件、整体挪 (12, 30)——真流程没有上游定位，找到的位置就是图上的位置。先换图再选中：眼前这张就是它
    pRig->hoPinned = trayImage(12.0, 30.0, 2);
    expect(pRig->selectNode(strNode), "node entry selected");
    expect(expandCav(pRig), "cavity section expanded by its toggle");
    CavityPage* pCav = cavPageOf(pRig->pPage);   // 20261111 ZJH 穴位部件
    expect(pCav != nullptr, "cavity page found in the template page");
    if (!pCav) return 1;
    settle(pRig);

    // ---- b. 在当前图上示教：写参数、个数与位置对、表格显示；一步撤销回到示教前；重做回来 ----
    const int nIdx0 = pRig->undoIndex();   // 20261111 ZJH 示教前撤销栈的位置
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "b: teach on the current image button clicked");
    expect(waitFor([&] { return pRig->cavities(strNode).size() == 2; }), "b: teach on the current image wrote 2 cavities", pRig->param(strNode, QStringLiteral("cavities")));
    settle(pRig);
    const QVector<CavityPt> vecWork = {{127.0, 350.0}, {127.0, 590.0}};   // 20261111 ZJH 期望：行 115 + 12，列 320 + 30、+240
    expect(closeTo(pRig->cavities(strNode), vecWork, 3.0), "b: positions are the found ones (image coordinates, no upstream base)", pRig->param(strNode, QStringLiteral("cavities")));
    expect(pRig->param(strNode, QStringLiteral("numMatches")) == QStringLiteral("3"), "b: the search count is the cavity count + 1", pRig->param(strNode, QStringLiteral("numMatches")));
    expect(!pRig->param(strNode, QStringLiteral("cavityFp")).isEmpty(), "b: the model fingerprint is written");
    pCav = cavPageOf(pRig->pPage);
    expect(tableIs(pCav, pRig->cavities(strNode)), "b: the table shows the taught cavities");
    expect(hasLabelContaining(pCav, cavityTeachText(2, false)), "b: the message says how many were taught", cavityTeachText(2, false));
    expect(pRig->undoIndex() == nIdx0 + 1, "b: exactly one undo step (still one after the evaluation went idle)", QStringLiteral("%1 -> %2").arg(nIdx0).arg(pRig->undoIndex()));
    // 20261111 ZJH I1：圈由评估画，正好等于穴数；核对结论由评估带出（同窗口那个函数）
    expect(waitRings(pRig, strNode, 2), "I1: exactly 2 cavity rings on the image after teaching 2", QString::number(ringsOf(pRig, strNode)));
    expect(waitFor([&] { return hasLabel(cavPageOf(pRig->pPage), cavityVerifyText(2, QVariantList{true, true}, 0)); }),
           "I1: the check text comes out of the evaluation", cavityVerifyText(2, QVariantList{true, true}, 0));
    QString strWhy;   // 20261111 ZJH 撤销的原因
    expect(pRig->pUndo->undo(&strWhy), "b: undo works", strWhy);
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(pRig->param(strNode, QStringLiteral("cavities")).isEmpty() && pRig->param(strNode, QStringLiteral("numMatches")) == QStringLiteral("1") && pRig->undoIndex() == nIdx0,
           "b: one undo puts every key back (cavities, fingerprint, search count)", pRig->param(strNode, QStringLiteral("numMatches")));
    expect(tableIs(pCav, {}), "b: undo empties the table");
    expect(waitFor([&] { return ringsOf(pRig, strNode) <= 1; }), "I9: after undo the cavity rings are gone (only the single match mark is left: the evaluation re-ran on the restored solution)", QString::number(ringsOf(pRig, strNode)));
    expect(pRig->pUndo->redo(&strWhy), "b: redo works", strWhy);
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(closeTo(pRig->cavities(strNode), vecWork, 3.0) && tableIs(pCav, pRig->cavities(strNode)), "b: redo brings the cavities and the table back");
    expect(waitRings(pRig, strNode, 2), "I9: after redo the rings are back and exactly 2", QString::number(ringsOf(pRig, strNode)));
    expect(waitFor([&] { return hasLabel(cavPageOf(pRig->pPage), cavityVerifyText(2, QVariantList{true, true}, 0)); }), "I9: after redo the check text is back");

    // ---- c. 在参考图上示教：找到的就是参考系坐标（参考图满盘 3 个），替换原来的；圈数正好 3（不是 2 旧 + 3 新）----
    pCav = cavPageOf(pRig->pPage);
    expect(clickButton(pCav, QStringLiteral("在参考图上示教")), "c: teach on the reference image button clicked");
    expect(waitFor([&] { return pRig->cavities(strNode).size() == 3; }), "c: teach on the reference image wrote 3 cavities", pRig->param(strNode, QStringLiteral("cavities")));
    settle(pRig);
    const QVector<CavityPt> vecRef = {{115.0, 320.0}, {115.0, 560.0}, {115.0, 800.0}};   // 20261111 ZJH 期望：参考图上三个件
    expect(closeTo(pRig->cavities(strNode), vecRef, 3.0), "c: positions are the reference-image ones", pRig->param(strNode, QStringLiteral("cavities")));
    expect(pRig->param(strNode, QStringLiteral("numMatches")) == QStringLiteral("4"), "c: the search count is 4", pRig->param(strNode, QStringLiteral("numMatches")));
    pCav = cavPageOf(pRig->pPage);
    expect(hasLabelContaining(pCav, cavityTeachText(3, true)) && hasLabelContaining(pCav, QStringLiteral("替换了原来的 2 个")), "c: the message says 3 taught and the old 2 replaced");
    expect(waitRings(pRig, strNode, 3), "I1: exactly 3 rings after teaching 3 (not 2 old + 3 new)", QString::number(ringsOf(pRig, strNode)));
    // 20261111 ZJH 眼前这张调机图只有两个件（挪过 (12,30)）：三穴缺 3 号
    expect(waitFor([&] { return hasLabel(cavPageOf(pRig->pPage), cavityVerifyText(3, QVariantList{true, true, false}, 0)); }),
           "f: the check after teaching reports the missing cavity (same text function as the old window)", cavityVerifyText(3, QVariantList{true, true, false}, 0));
    if (const QString strShot = qEnvironmentVariable("QUARTZ_SHOT_DIR"); !strShot.isEmpty()) {   // 20261111 ZJH 设了就存一张样子的截图（人工看效果用，用例不依赖）
        pRig->pPage->resize(1280, 1350);   // 20261111 ZJH 拉高：右栏的穴位区整块看得全（平时右栏竖向滚动）
        pump(400);
        pRig->pPage->grab().save(strShot + QStringLiteral("/s2_cavity.png"));
    }

    // ---- I1 换图：点「从文件打开…」翻到满盘的图 → 圈还是 3、结论跟新图（三穴全有料）走；再翻到多一个件的图 → 一个穴位外 ----
    expect(flipTo(pRig, trayImage(0.0, 0.0, 3)), "I1: open a full tray from file");
    expect(waitRings(pRig, strNode, 3), "I1: after flipping the image the rings are exactly 3", QString::number(ringsOf(pRig, strNode)));
    expect(waitFor([&] { return hasLabel(cavPageOf(pRig->pPage), cavityVerifyText(3, QVariantList{true, true, true}, 0)); }),
           "I1: after flipping the image the check follows the new image (all filled)", cavityVerifyText(3, QVariantList{true, true, true}, 0));
    expect(flipTo(pRig, trayImage(0.0, 0.0, 4)), "f: open a tray with an extra part from file");
    expect(waitFor([&] { return hasLabel(cavPageOf(pRig->pPage), cavityVerifyText(3, QVariantList{true, true, true}, 1)); }),
           "f: an extra part reports one outside the cavities", cavityVerifyText(3, QVariantList{true, true, true}, 1));
    expect(waitRings(pRig, strNode, 3), "I1: still exactly 3 rings with an extra part (the outside mark is not a ring)", QString::number(ringsOf(pRig, strNode)));
    // 20261111 ZJH 回到缺一个件的图，点「核对」：同一条评估路，结论回到缺穴
    expect(flipTo(pRig, trayImage(0.0, 0.0, 2)), "f: open a tray with a missing part");
    pCav = cavPageOf(pRig->pPage);
    expect(clickButton(pCav, QStringLiteral("核对")), "f: the check button clicked");
    expect(waitFor([&] { return hasLabel(cavPageOf(pRig->pPage), cavityVerifyText(3, QVariantList{true, true, false}, 0)); }),
           "f: the check button re-evaluates and reports the missing cavity", cavityVerifyText(3, QVariantList{true, true, false}, 0));
    expect(pRig->undoIndex() == nIdx0 + 1 + 1, "b: evaluations never touch the undo stack (teach, undo-popped redo, teach again)", QString::number(pRig->undoIndex()));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavmerge
// ============================================================================
int scenarioCavMerge(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, Layout::Plain), "rig set up");
    Theme::instance().apply(ThemeKind::Light);   // 20261111 ZJH 套上全局样式表
    const QString strNode = QStringLiteral("找件");   // 20261111 ZJH 被测节点
    pRig->hoPinned = trayImage(0.0, 0.0, 2);   // 20261111 ZJH 先在两个件的图上示教 2 个穴
    expect(pRig->selectNode(strNode), "node entry selected");
    expect(expandCav(pRig), "cavity section expanded");
    CavityPage* pCav = cavPageOf(pRig->pPage);   // 20261111 ZJH 穴位部件
    expect(pCav != nullptr, "cavity page found in the template page");
    if (!pCav) return 1;
    settle(pRig);
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "d: teach clicked");
    expect(waitFor([&] { return pRig->cavities(strNode).size() == 2; }), "d: 2 cavities taught");
    settle(pRig);
    const QVector<CavityPt> vecOld = pRig->cavities(strNode);   // 20261111 ZJH 补之前的两个穴

    // ---- d. 补新穴：翻到多一个件的图 → 3 个穴，原来两个的编号与位置不动 ----
    expect(flipTo(pRig, trayImage(0.0, 0.0, 3)), "d: open a 3-part tray");
    pCav = cavPageOf(pRig->pPage);
    const int nIdxD = pRig->undoIndex();   // 20261111 ZJH 补之前撤销栈的位置
    expect(clickButton(pCav, QStringLiteral("补上这次找到的新件")), "d: merge clicked");
    expect(waitFor([&] { return pRig->cavities(strNode).size() == 3; }), "d: merging added one cavity", pRig->param(strNode, QStringLiteral("cavities")));
    settle(pRig);
    const QVector<CavityPt> vecNew = pRig->cavities(strNode);   // 20261111 ZJH 补之后
    expect(vecNew.size() == 3 && closeTo(vecNew.mid(0, 2), vecOld, 0.02), "d: the first two cavities keep number and position", pRig->param(strNode, QStringLiteral("cavities")));
    expect(vecNew.size() == 3 && std::abs(vecNew[2].dCol - 800.0) < 3.0 && std::abs(vecNew[2].dRow - 115.0) < 3.0, "d: the new one is appended last", pRig->param(strNode, QStringLiteral("cavities")));
    expect(pRig->param(strNode, QStringLiteral("numMatches")) == QStringLiteral("4"), "d: the search count follows (cavities + 1)");
    expect(pRig->undoIndex() == nIdxD + 1, "d: merging is exactly one undo step (and stays one after the evaluation)");
    expect(hasLabelContaining(cavPageOf(pRig->pPage), QStringLiteral("补了 1 个新穴")), "d: the message says one cavity was added");
    expect(waitRings(pRig, strNode, 3), "I1: 3 rings after merging", QString::number(ringsOf(pRig, strNode)));
    // 20261111 ZJH 再补一次：都在已有穴上，没有新件，不写、不进栈
    pCav = cavPageOf(pRig->pPage);
    const int nIdxD2 = pRig->undoIndex();   // 20261111 ZJH 第二次补之前
    expect(clickButton(pCav, QStringLiteral("补上这次找到的新件")), "d: merge clicked again");
    expect(waitFor([&] { return hasLabelContaining(cavPageOf(pRig->pPage), QStringLiteral("没有新件可补")); }), "d: nothing new to add is said");
    expect(pRig->undoIndex() == nIdxD2 && pRig->cavities(strNode).size() == 3, "d: nothing written, no undo step");
    settle(pRig);

    // ---- e. 归位：模型框改过（模型改过）→ 提醒露出；调机图整体平移后归位 → 穴位跟着件走，编号不动，提醒消失 ----
    expect(externalSet(pRig, strNode, QStringLiteral("modelRoi"), roiBox(62.0, 262.0, 172.0, 382.0)), "e: model region changed");
    pRig->pCtl->refresh();   // 20261111 ZJH 页面按方案重读
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    QLabel* pStale = pCav ? pCav->findChild<QLabel*>(QStringLiteral("cavityStale")) : nullptr;   // 20261111 ZJH 「模型改过」提醒
    expect(pStale != nullptr && pStale->isVisibleTo(pCav), "e: the model-changed reminder shows");
    expect(flipTo(pRig, trayImage(8.0, -10.0, 3)), "e: open a shifted tray");   // 20261111 ZJH 料盘整体挪了
    pCav = cavPageOf(pRig->pPage);
    const QVector<CavityPt> vecBefore = pRig->cavities(strNode);   // 20261111 ZJH 归位前
    const int nIdxE = pRig->undoIndex();   // 20261111 ZJH 归位前撤销栈的位置
    expect(clickButton(pCav, QStringLiteral("按新模型重新归位")), "e: relocate clicked");
    const QVector<CavityPt> vecMoved = {{125.0, 312.0}, {125.0, 552.0}, {125.0, 792.0}};   // 20261111 ZJH 期望：新模型中心 (117, 322) 随件挪 (8, -10)
    expect(waitFor([&] { return closeTo(pRig->cavities(strNode), vecMoved, 4.0); }), "e: the cavities follow the shifted parts", pRig->param(strNode, QStringLiteral("cavities")));
    expect(pRig->cavities(strNode).size() == vecBefore.size(), "e: the numbering and count are unchanged");
    settle(pRig);
    expect(pRig->undoIndex() == nIdxE + 1, "e: relocating is exactly one undo step");
    pCav = cavPageOf(pRig->pPage);
    pStale = pCav ? pCav->findChild<QLabel*>(QStringLiteral("cavityStale")) : nullptr;
    expect(pStale != nullptr && !pStale->isVisibleTo(pCav), "e: the reminder is gone after relocating");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavedit
// ============================================================================
int scenarioCavEdit(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, Layout::Plain), "rig set up");
    Theme::instance().apply(ThemeKind::Light);   // 20261111 ZJH 套上全局样式表
    const QString strNode = QStringLiteral("找件");     // 20261111 ZJH 被测节点
    const QString strOther = QStringLiteral("找件B");   // 20261111 ZJH 另一个匹配节点
    expect(pRig->selectNode(strNode), "node entry selected");
    expect(expandCav(pRig), "cavity section expanded");
    CavityPage* pCav = cavPageOf(pRig->pPage);   // 20261111 ZJH 穴位部件
    expect(pCav != nullptr, "cavity page found in the template page");
    if (!pCav) return 1;
    QString strWhy;   // 20261111 ZJH 撤销的原因

    // ---- h. 外部改 cavities（直接写方案）：表格跟上 ----
    const QString strJson0 = QStringLiteral(R"js([{"r":100,"c":100},{"r":100,"c":300},{"r":300,"c":100},{"r":300,"c":300}])js");   // 20261111 ZJH 两行两列
    expect(externalSet(pRig, strNode, QStringLiteral("cavities"), strJson0), "h: cavities written from outside");
    pRig->pCtl->refresh();   // 20261111 ZJH 页面按方案重读
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(tableIs(pCav, parseCavityJson(strJson0)), "h: the table follows an outside change");

    // ---- g1. 表格改一格坐标 → 写入，一步可撤销；单元格自己的信号里不重摆表格（未证实 1）----
    QTableWidget* pT = tableOf(pCav);   // 20261111 ZJH 表格
    expect(pT != nullptr && pT->rowCount() == 4, "g: the table has 4 rows");
    if (!pT || pT->rowCount() != 4) return 1;
    int nIdx = pRig->undoIndex();   // 20261111 ZJH 改之前
    pT->item(0, 1)->setText(QStringLiteral("120.5"));   // 20261111 ZJH 第 1 号穴的行 100 → 120.5
    settle(pRig);
    expect(std::abs(pRig->cavities(strNode).value(0).dRow - 120.5) < 0.01 && pRig->cavities(strNode).size() == 4, "g: editing a cell writes the cavity", pRig->param(strNode, QStringLiteral("cavities")));
    expect(pRig->undoIndex() == nIdx + 1, "g: the cell edit is one undo step");
    expect(cavPageOf(pRig->pPage)->deferredRebuilds() == 0, "U1: the table is never rebuilt inside the cell's own signal (nothing had to be deferred)", QString::number(cavPageOf(pRig->pPage)->deferredRebuilds()));
    expect(pRig->pUndo->undo(&strWhy), "g: undo the cell edit", strWhy);
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(std::abs(pRig->cavities(strNode).value(0).dRow - 100.0) < 0.01 && tableIs(pCav, parseCavityJson(strJson0)), "g: undo puts the cell back");

    // ---- g2. 选中一行删掉 → 后面的号往前补，一步可撤销 ----
    pT = tableOf(pCav);
    pT->selectRow(1);   // 20261111 ZJH 选中 2 号穴（用户点行头）
    nIdx = pRig->undoIndex();
    expect(clickButton(pCav, QStringLiteral("删除选中")), "g: delete clicked");
    settle(pRig);
    expect(pRig->cavities(strNode).size() == 3 && std::abs(pRig->cavities(strNode).value(1).dRow - 300.0) < 0.01, "g: the second cavity is gone and the rest move up", pRig->param(strNode, QStringLiteral("cavities")));
    expect(pRig->undoIndex() == nIdx + 1, "g: delete is one undo step");
    expect(pRig->pUndo->undo(&strWhy), "g: undo the delete", strWhy);
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(pRig->cavities(strNode).size() == 4 && tableIs(pCav, parseCavityJson(strJson0)), "g: undo brings the deleted cavity back");

    // ---- g3. 手填一个穴（离已有的都远）→ 号接在最后；太近的拒绝 ----
    QList<QDoubleSpinBox*> lstSpins = spinsOf(pCav);   // 20261111 ZJH 手填行、手填列、容差
    expect(lstSpins.size() == 3, "g: the page has three spin boxes (add row, add column, tolerance)", QString::number(lstSpins.size()));
    if (lstSpins.size() != 3) return 1;
    lstSpins[0]->setValue(500.0);   // 20261111 ZJH 手填的行
    lstSpins[1]->setValue(500.0);   // 20261111 ZJH 手填的列
    nIdx = pRig->undoIndex();
    expect(clickButton(pCav, QStringLiteral("加一个穴")), "g: add clicked");
    settle(pRig);
    expect(pRig->cavities(strNode).size() == 5 && std::abs(pRig->cavities(strNode).value(4).dRow - 500.0) < 0.01 && std::abs(pRig->cavities(strNode).value(4).dCol - 500.0) < 0.01,
           "g: the hand-added cavity is appended", pRig->param(strNode, QStringLiteral("cavities")));
    expect(pRig->undoIndex() == nIdx + 1, "g: add is one undo step");
    pCav = cavPageOf(pRig->pPage);
    lstSpins = spinsOf(pCav);
    lstSpins[0]->setValue(100.0);   // 20261111 ZJH 与 1 号穴 (100, 100) 重合
    lstSpins[1]->setValue(100.0);
    nIdx = pRig->undoIndex();
    expect(clickButton(pCav, QStringLiteral("加一个穴")), "g: add on top of an existing cavity clicked");
    settle(pRig);
    expect(pRig->cavities(strNode).size() == 5 && pRig->undoIndex() == nIdx, "g: a cavity too close to an existing one is refused (nothing written)");
    expect(pRig->pUndo->undo(&strWhy), "g: undo the add", strWhy);
    settle(pRig);
    expect(pRig->cavities(strNode).size() == 4, "g: undo takes the added cavity back");

    // ---- g4. 重新编号：先列后行、左上起 → 一步可撤销，顺序按列排 ----
    pCav = cavPageOf(pRig->pPage);
    QList<QComboBox*> lstCombos = pCav->findChildren<QComboBox*>();   // 20261111 ZJH 编号方式、起点角
    expect(lstCombos.size() == 2, "g: two numbering combos", QString::number(lstCombos.size()));
    if (lstCombos.size() != 2) return 1;
    lstCombos[0]->setCurrentIndex(1);   // 20261111 ZJH 先列后行
    nIdx = pRig->undoIndex();
    expect(clickButton(pCav, QStringLiteral("重新编号")), "g: renumber clicked");
    settle(pRig);
    const QVector<CavityPt> vecCol = pRig->cavities(strNode);   // 20261111 ZJH 重排后
    expect(vecCol.size() == 4 && closeTo(vecCol, {{100.0, 100.0}, {300.0, 100.0}, {100.0, 300.0}, {300.0, 300.0}}, 0.02), "g: renumbering column by column", pRig->param(strNode, QStringLiteral("cavities")));
    expect(pRig->undoIndex() == nIdx + 1, "g: renumber is one undo step");
    expect(pRig->pUndo->undo(&strWhy), "g: undo the renumbering", strWhy);
    settle(pRig);
    expect(closeTo(pRig->cavities(strNode), parseCavityJson(strJson0), 0.02), "g: undo puts the numbering back");

    // ---- g5. 改容差 → cavityTol 写入，一步可撤销 ----
    pCav = cavPageOf(pRig->pPage);
    lstSpins = spinsOf(pCav);
    nIdx = pRig->undoIndex();
    lstSpins[2]->setValue(30.0);   // 20261111 ZJH 容差 0（自动）→ 30
    settle(pRig);
    expect(std::abs(pRig->param(strNode, QStringLiteral("cavityTol")).toDouble() - 30.0) < 0.01, "g: the tolerance is written", pRig->param(strNode, QStringLiteral("cavityTol")));
    expect(pRig->undoIndex() == nIdx + 1, "g: the tolerance edit is one undo step");
    expect(pRig->pUndo->undo(&strWhy), "g: undo the tolerance", strWhy);
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(pRig->param(strNode, QStringLiteral("cavityTol")).toDouble() < 0.01 && spinsOf(pCav).value(2) && spinsOf(pCav).value(2)->value() < 0.01, "g: undo puts the tolerance back (box too)");

    // ---- g6. 清空穴位（确认框点「是」）→ cavities 清空，一步可撤销 ----
    nIdx = pRig->undoIndex();
    QString strYesText, strNoText;   // 20261112 ZJH 走查修复二项 4b：确认框两颗标准按钮的字（进程没装 Qt 译文，不改字就是英文 Yes / No）
    bool bDefaultIsNo = false;       // 20261112 ZJH 评审建议 9：清空是破坏性操作，缺省按钮是「否」
    QTimer::singleShot(300, [&strYesText, &strNoText, &bDefaultIsNo] {   // 20261111 ZJH 确认框出来后替用户点「是」
        if (auto* pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            bDefaultIsNo = pBox->defaultButton() == pBox->button(QMessageBox::No);
            if (QAbstractButton* pNo = pBox->button(QMessageBox::No)) strNoText = pNo->text();   // 20261112 ZJH 记「否」的字
            if (QAbstractButton* pYes = pBox->button(QMessageBox::Yes)) { strYesText = pYes->text(); pYes->click(); }
        }
    });
    expect(clickButton(pCav, QStringLiteral("清空穴位")), "g: clear clicked");
    expect(strYesText.contains(QStringLiteral("是")) && strNoText.contains(QStringLiteral("否")), "4b: the clear-cavities confirm box's standard buttons read in Chinese", strYesText + QStringLiteral(" / ") + strNoText);
    expect(bDefaultIsNo, "9: the destructive confirm box defaults to No");
    expect(waitFor([&] { return pRig->cavities(strNode).isEmpty(); }, 8000), "g: clearing empties the cavities", pRig->param(strNode, QStringLiteral("cavities")));
    settle(pRig);
    expect(pRig->undoIndex() == nIdx + 1, "g: clear is one undo step");
    expect(pRig->pUndo->undo(&strWhy), "g: undo the clear", strWhy);
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(closeTo(pRig->cavities(strNode), parseCavityJson(strJson0), 0.02) && tableIs(pCav, parseCavityJson(strJson0)), "g: undo brings the cavities back");

    // ---- h2. 换到别的条目再回来不丢；别的条目的穴位互不串 ----
    expect(pRig->selectNode(strOther), "h: other entry selected");
    pCav = cavPageOf(pRig->pPage);
    expect(tableIs(pCav, {}), "h: the other node has no cavities, its table is empty");
    expect(pRig->selectNode(strNode), "h: back to the first entry");
    pCav = cavPageOf(pRig->pPage);
    expect(tableIs(pCav, parseCavityJson(strJson0)), "h: back on the first entry the cavities are still there");
    settle(pRig);
    // 20261111 ZJH 换方案（reset）：页面不悬空，表格与结果行清空（选中也清了）
    pRig->pCtl->reset();
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(pCav != nullptr, "h: the cavity page survives a solution reset");
    expect(tableIs(pCav, {}) && messageOf(pCav).isEmpty(), "h: after a solution reset the table and the message line are empty", messageOf(pCav));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavperm：没权限 / 权限框里方案变了
// ============================================================================
int scenarioCavPerm(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, Layout::Plain), "rig set up");
    const QString strNode = QStringLiteral("找件");   // 20261111 ZJH 被测节点
    pRig->hoPinned = trayImage(0.0, 0.0, 2);
    const QString strJson0 = QStringLiteral(R"js([{"r":100,"c":100},{"r":100,"c":300}])js");   // 20261111 ZJH 起始两个穴
    expect(externalSet(pRig, strNode, QStringLiteral("cavities"), strJson0), "cavities written from outside");
    expect(pRig->selectNode(strNode), "node entry selected");
    expect(expandCav(pRig), "cavity section expanded (it has cavities)");
    settle(pRig);
    CavityPage* pCav = cavPageOf(pRig->pPage);
    expect(pCav != nullptr && tableIs(pCav, parseCavityJson(strJson0)), "the table shows the 2 cavities");
    if (!pCav) return 1;

    // ---- G3 / I3：没权限 ----
    pRig->bPermit = false;
    const int nIdx = pRig->undoIndex();
    QTableWidget* pT = tableOf(pCav);
    expect(pT != nullptr, "table found");
    if (pT) pT->item(0, 1)->setText(QStringLiteral("150"));   // 20261111 ZJH 没权限时改格子
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(pRig->param(strNode, QStringLiteral("cavities")) == strJson0, "G3: without permission a cell edit writes nothing", pRig->param(strNode, QStringLiteral("cavities")));
    expect(tableIs(pCav, parseCavityJson(strJson0)), "I3: the refused cell goes back to the solution's value", tableOf(pCav) && tableOf(pCav)->item(0, 1) ? tableOf(pCav)->item(0, 1)->text() : QString());
    QList<QDoubleSpinBox*> lstSpins = spinsOf(pCav);
    if (lstSpins.size() == 3) lstSpins[2]->setValue(25.0);   // 20261111 ZJH 没权限时改容差
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(pRig->param(strNode, QStringLiteral("cavityTol")).toDouble() < 0.01, "G3: without permission the tolerance is not written", pRig->param(strNode, QStringLiteral("cavityTol")));
    expect(spinsOf(pCav).value(2) && spinsOf(pCav).value(2)->value() < 0.01, "I3: the refused tolerance box goes back", spinsOf(pCav).value(2) ? QString::number(spinsOf(pCav).value(2)->value()) : QString());
    pRig->hoPinned = trayImage(0.0, 0.0, 3);
    flipTo(pRig, trayImage(0.0, 0.0, 3));
    pCav = cavPageOf(pRig->pPage);
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "I8: teach clicked without permission");
    pump(300);
    expect(!pRig->pCtl->cavity()->busy(), "I8: without permission nothing is dispatched (permission asked before the run)");
    expect(!messageOf(cavPageOf(pRig->pPage)).contains(QStringLiteral("正在找")), "I8: the result line never stays on 'looking for parts'", messageOf(cavPageOf(pRig->pPage)));
    expect(messageOf(cavPageOf(pRig->pPage)).contains(QStringLiteral("权限")), "I8: the refusal says there is no permission (asked before the run, not after)", messageOf(cavPageOf(pRig->pPage)));
    expect(pRig->param(strNode, QStringLiteral("cavities")) == strJson0 && pRig->undoIndex() == nIdx, "G3: without permission teaching writes nothing and adds no undo step");
    // 20261111 ZJH 有权限了再点：能示教（说明上面不是别的原因拒的）
    pRig->bPermit = true;
    pCav = cavPageOf(pRig->pPage);
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "teach clicked with permission");
    expect(waitFor([&] { return pRig->cavities(strNode).size() == 3; }), "with permission teaching writes 3 cavities", pRig->param(strNode, QStringLiteral("cavities")));
    settle(pRig);

    // ---- I4：权限框里方案被换掉（节点没了）→ 说「已不在」，不崩 ----
    pCav = cavPageOf(pRig->pPage);
    pRig->fnOnPermit = [pRig] {   // 20261111 ZJH 权限框期间：把节点和它的边从方案里删掉
        qv::StationDef* pSt = pRig->sol.station(QString::fromLatin1(kSt));
        if (!pSt) return;
        for (qsizetype i = pSt->flow.nodes.size() - 1; i >= 0; --i) if (pSt->flow.nodes[i].strName == QStringLiteral("找件")) pSt->flow.nodes.removeAt(i);
        for (qsizetype i = pSt->flow.edges.size() - 1; i >= 0; --i) if (pSt->flow.edges[i].strTo == QStringLiteral("找件")) pSt->flow.edges.removeAt(i);
        pRig->fnOnPermit = nullptr;
    };
    QTableWidget* pT2 = tableOf(pCav);
    if (pT2 && pT2->item(0, 1)) pT2->item(0, 1)->setText(QStringLiteral("111"));   // 20261111 ZJH 改一格：写回前问权限
    settle(pRig);
    // 20261111 ZJH 节点没了 → 条目不再是匹配 → 穴位区整块藏起（部件里的字也清了）；会话记的话还在：说节点已不在
    expect(pRig->pCtl->cavity()->message().contains(QStringLiteral("已不在")) && pRig->pCtl->cavity()->messageIsError(),
           "I4: when the node vanished during the permission box the session says it is gone (and does not touch a dangling node)", pRig->pCtl->cavity()->message());
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavrace：示教在途的各种变故
// ============================================================================
int scenarioCavRace(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, Layout::Plain), "rig set up");
    const QString strNode = QStringLiteral("找件");     // 20261111 ZJH 被测节点
    const QString strOther = QStringLiteral("找件B");   // 20261111 ZJH 另一个节点
    pRig->hoPinned = trayImage(0.0, 0.0, 3);
    expect(pRig->selectNode(strNode), "node entry selected");
    expect(expandCav(pRig), "cavity section expanded");
    settle(pRig);
    CavityPage* pCav = cavPageOf(pRig->pPage);
    if (!pCav) return 1;
    QString strWhy;   // 20261111 ZJH 撤销的原因

    // ---- G1：示教中换条目 → 结果丢弃，不写到原节点也不写到新选中的节点 ----
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "G1: teach clicked");
    pRig->selectNode(strOther);   // 20261111 ZJH 马上换条目（里面转事件，示教那一轮在这期间回来）
    settle(pRig);
    expect(pRig->cavities(strNode).isEmpty() && pRig->cavities(strOther).isEmpty(), "G1: the result of a teach that was running when the entry changed is dropped", pRig->param(strNode, QStringLiteral("cavities")));
    expect(!hasLabelContaining(cavPageOf(pRig->pPage), cavityTeachText(3, false)), "G1: the other entry does not show the dropped teach's message");
    expect(pRig->selectNode(strNode), "back to the first entry");
    settle(pRig);

    // ---- G2：示教在跑时撤销被拦并说原因；跑完能撤 ----
    pCav = cavPageOf(pRig->pPage);
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "G2: teach clicked");
    expect(waitFor([&] { return pRig->cavities(strNode).size() == 3; }), "G2: the first teach wrote 3 cavities");
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "G2: teach clicked again");
    const bool bUndoDuring = pRig->pUndo->undo(&strWhy);   // 20261111 ZJH 马上撤（示教那一轮还在路上）
    expect(!bUndoDuring && strWhy.contains(QStringLiteral("穴位")), "G2: undo is refused while a teach runs, with a reason about cavities", strWhy);
    settle(pRig);
    expect(pRig->pUndo->undo(&strWhy), "G2: once the teach is done undo works", strWhy);
    settle(pRig);
    expect(pRig->cavities(strNode).isEmpty(), "G2: undo takes the taught cavities back");

    // ---- I5 / G11：示教在途模型被改（外部写模型框）→ 位置按旧模型找的，不写，提示重新示教 ----
    pCav = cavPageOf(pRig->pPage);
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "I5: teach clicked");
    expect(externalSet(pRig, strNode, QStringLiteral("modelRoi"), roiBox(62.0, 262.0, 172.0, 382.0)), "I5: the model region is changed while the teach runs");
    settle(pRig);
    expect(pRig->cavities(strNode).isEmpty(), "I5: a teach whose model changed in flight writes nothing", pRig->param(strNode, QStringLiteral("cavities")));
    expect(hasLabelContaining(cavPageOf(pRig->pPage), QStringLiteral("示教期间模型改过")), "I5: the page says the model changed during teaching", messageOf(cavPageOf(pRig->pPage)));

    // ---- G10：示教在途析构页面与控制器：进程照常往下走 ----
    pCav = cavPageOf(pRig->pPage);
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "G10: teach clicked before destroying the controller");
    delete pRig->pPage;   // 20261111 ZJH 先删页面
    pRig->pPage = nullptr;
    delete pRig->pCtl;    // 20261111 ZJH 再删控制器（示教那一轮的执行器在它里面，析构等它收尾）
    pRig->pCtl = nullptr;
    pump(500);
    expect(true, "G10: destroying the controller with a teach in flight did not crash");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavsrc：图像来源 / 没有图 / 找不到 / 没有参考图 / 逐个检测区 / 多图像源
// ============================================================================
int scenarioCavSrc(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, Layout::Plain), "rig set up");
    const QString strNode = QStringLiteral("找件");   // 20261111 ZJH 被测节点
    pRig->hoPinned = trayImage(0.0, 0.0, 3);
    expect(pRig->selectNode(strNode), "node entry selected");
    expect(expandCav(pRig), "cavity section expanded");
    settle(pRig);
    CavityPage* pCav = cavPageOf(pRig->pPage);
    if (!pCav) return 1;

    // ---- I2：图像来源不是调机图（切到训练图）→ 在眼前图上做的三种动作被拒并说怎么办 ----
    pRig->pPage->sourceCombo()->setCurrentIndex(0);   // 20261111 ZJH 来源下拉：训练图
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "I2: teach clicked while looking at the training image");
    pump(300);
    expect(pRig->cavities(strNode).isEmpty() && !pRig->pCtl->cavity()->busy(), "I2: teaching on a non-setup image is refused (nothing written, nothing running)");
    expect(messageOf(cavPageOf(pRig->pPage)).contains(QStringLiteral("图像来源")), "I2: the refusal says to switch the image source", messageOf(cavPageOf(pRig->pPage)));
    pRig->pPage->sourceCombo()->setCurrentIndex(1);   // 20261111 ZJH 切回当前帧
    settle(pRig);

    // ---- G5：个数不够（一个件都没有）----
    flipTo(pRig, trayImage(0.0, 0.0, 0));
    pCav = cavPageOf(pRig->pPage);
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "G5: teach clicked on an empty tray");
    expect(waitFor([&] { return hasLabelContaining(cavPageOf(pRig->pPage), cavityTeachText(0, false)); }), "G5: no part found says so", cavityTeachText(0, false));
    expect(pRig->cavities(strNode).isEmpty(), "G5: nothing written when no part is found");

    // ---- G5：没有调机图（钩子交空图）→ 说没有图 ----
    pRig->hoPinned = HalconCpp::HImage();
    pRig->selectNode(QStringLiteral("找件B"));
    pRig->selectNode(strNode);
    pRig->pPage->sourceCombo()->setCurrentIndex(1);   // 20261111 ZJH 来源「当前帧」（没有调机图时选中会退回训练图）
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "G5: teach clicked without any image");
    pump(300);
    expect(messageOf(cavPageOf(pRig->pPage)).contains(QStringLiteral("没有图")), "G5: no image says so", messageOf(cavPageOf(pRig->pPage)));
    // 20261112 ZJH 走查修复二项 4a：没有调机图时「试跑一帧」不会拍帧——提示不叫人去点它，改说「用最新一帧」/「从文件打开…」
    expect(!messageOf(cavPageOf(pRig->pPage)).contains(QStringLiteral("试跑一帧")) && messageOf(cavPageOf(pRig->pPage)).contains(QStringLiteral("用最新一帧")),
           "4a: the no-image hint does not send people to the trial-run button (a dead end) but to the real ways", messageOf(cavPageOf(pRig->pPage)));
    expect(!pRig->pCtl->cavity()->busy() && !messageOf(cavPageOf(pRig->pPage)).contains(QStringLiteral("正在找")), "G5: nothing running, the line is not stuck on looking for parts");

    // ---- G5：读不出参考图 ----
    QFile::remove(pRig->strRef);   // 20261111 ZJH 参考图没了
    pCav = cavPageOf(pRig->pPage);
    expect(clickButton(pCav, QStringLiteral("在参考图上示教")), "G5: teach on the reference clicked after the file is gone");
    pump(300);
    expect(messageOf(cavPageOf(pRig->pPage)).contains(QStringLiteral("读不出参考图")), "G5: an unreadable reference image says so", messageOf(cavPageOf(pRig->pPage)));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavregion：逐个检测区内的节点不能示教（G4）
// ============================================================================
int scenarioCavRegion(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, Layout::Region), "rig set up (per-instance region)");
    pRig->hoPinned = trayImage(0.0, 0.0, 3);
    expect(pRig->selectNode(QStringLiteral("区内")), "the in-region node is selected");
    expect(expandCav(pRig), "cavity section expanded");
    settle(pRig);
    CavityPage* pCav = cavPageOf(pRig->pPage);
    if (!pCav) return 1;
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "G4: teach clicked on a node inside a per-instance region");
    pump(300);
    expect(messageOf(cavPageOf(pRig->pPage)).contains(QStringLiteral("逐个检测区")), "G4: the refusal names the per-instance region", messageOf(cavPageOf(pRig->pPage)));
    expect(pRig->cavities(QStringLiteral("区内")).isEmpty() && !pRig->pCtl->cavity()->busy(), "G4: nothing written, nothing running");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavmulti：多图像源第二路上的节点示教位置取自第二路的图（G9）
// ============================================================================
int scenarioCavMulti(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up (two file sources)");
    pRig->hoPinned = trayImage(0.0, 0.0, 3);   // 20261111 ZJH 第一路的调机图（满盘三个）
    auto pFrameB = std::make_shared<quartz::abi::Frame>();   // 20261111 ZJH 第二路钉的图：两个件、挪 (7, 9)
    pFrameB->hoImage = trayImage(7.0, 9.0, 2);
    pRig->mapPins.insert(QStringLiteral("源B"), pFrameB);
    expect(pRig->selectNode(QStringLiteral("找件B")), "the second route's entry is selected");
    expect(expandCav(pRig), "cavity section expanded");
    settle(pRig);
    CavityPage* pCav = cavPageOf(pRig->pPage);
    if (!pCav) return 1;
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "G9: teach clicked on the second route's node");
    expect(waitFor([&] { return !pRig->cavities(QStringLiteral("找件B")).isEmpty(); }, 30000), "G9: the second route's teach wrote cavities", messageOf(cavPageOf(pRig->pPage)));
    settle(pRig);
    // 20261111 ZJH 第二路的图上两个件：(122, 329)、(122, 569)；若吃了第一路的调机图 / 盘上的图会是三个
    expect(closeTo(pRig->cavities(QStringLiteral("找件B")), {{122.0, 329.0}, {122.0, 569.0}}, 4.0), "G9: positions come from the second route's own image", pRig->param(QStringLiteral("找件B"), QStringLiteral("cavities")));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavprod：生产精简态
// ============================================================================
int scenarioCavProd(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, Layout::Plain), "rig set up");
    const QString strNode = QStringLiteral("找件");
    pRig->hoPinned = trayImage(0.0, 0.0, 3);
    expect(externalSet(pRig, strNode, QStringLiteral("cavities"), QStringLiteral(R"js([{"r":115,"c":320},{"r":115,"c":560},{"r":115,"c":800}])js")), "cavities written");
    expect(pRig->selectNode(strNode), "node entry selected");
    settle(pRig);
    QWidget* pBox = cavBoxOf(pRig->pPage);
    expect(pBox != nullptr && pBox->isVisibleTo(pRig->pPage), "the cavity section shows in the debugging state");
    pRig->pPage->setProductionMode(true, QString::fromLatin1(kSt));   // 20261111 ZJH 现场改模板（生产精简态）
    settle(pRig);
    pBox = cavBoxOf(pRig->pPage);
    expect(pBox != nullptr && !pBox->isVisibleTo(pRig->pPage), "G7: the cavity section is hidden in the production-lite state");
    const int nIdx = pRig->undoIndex();
    pRig->pCtl->cavity()->teach(false);   // 20261111 ZJH 就算有人直接给会话发动作：生产态下它不起任何试跑
    pRig->pCtl->cavity()->verify();
    pump(300);
    expect(!pRig->pCtl->cavity()->busy() && pRig->undoIndex() == nIdx && pRig->cavities(strNode).size() == 3, "G7: no session run starts and nothing is written in the production-lite state");
    pRig->pPage->setProductionMode(false, QString());
    settle(pRig);
    pBox = cavBoxOf(pRig->pPage);
    expect(pBox != nullptr && pBox->isVisibleTo(pRig->pPage), "G7: leaving the production-lite state shows the cavity section again");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavtol：评估在途连拨容差
// ============================================================================
int scenarioCavTol(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, Layout::Plain), "rig set up");
    const QString strNode = QStringLiteral("找件");
    pRig->hoPinned = trayImage(0.0, 0.0, 3);
    expect(pRig->selectNode(strNode), "node entry selected");
    expect(expandCav(pRig), "cavity section expanded");
    settle(pRig);
    CavityPage* pCav = cavPageOf(pRig->pPage);
    if (!pCav) return 1;
    pRig->pEvalDelay->store(700);   // 20261111 ZJH 评估慢一点：写完穴位后评估在途的窗口够长
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "teach clicked");
    expect(waitFor([&] { return pRig->cavities(strNode).size() == 3; }), "3 cavities taught");
    // 20261111 ZJH 不等评估空闲：马上连拨容差（箭头每点一下一个值）
    pRig->pUndo->setClockFn([] { return qint64(5000); });   // 20261111 ZJH 钟钉住：1 s 内的同键步合并
    const int nIdx = pRig->undoIndex();
    pCav = cavPageOf(pRig->pPage);
    QList<QDoubleSpinBox*> lstSpins = spinsOf(pCav);
    expect(lstSpins.size() == 3, "three spin boxes", QString::number(lstSpins.size()));
    if (lstSpins.size() != 3) return 1;
    bool bStillRunning = !evalIdle(pRig);   // 20261111 ZJH 此刻评估 / 会话还在跑（排着）
    for (double dTol : {20.0, 30.0, 40.0}) {   // 20261111 ZJH 连拨三下
        spinsOf(cavPageOf(pRig->pPage)).value(2)->setValue(dTol);
        pump(30);
    }
    settle(pRig);
    expect(bStillRunning, "G12: the tolerance was changed while the evaluation after teaching was still in flight");
    expect(std::abs(pRig->param(strNode, QStringLiteral("cavityTol")).toDouble() - 40.0) < 0.01, "G12: the final tolerance value is right", pRig->param(strNode, QStringLiteral("cavityTol")));
    expect(!pRig->pCtl->cavity()->messageIsError(), "I7: no red message while the evaluation is in flight", pRig->pCtl->cavity()->message());
    expect(pRig->undoIndex() == nIdx + 1, "S3: three quick tolerance changes within 1 s merge into one undo step", QStringLiteral("%1 -> %2").arg(nIdx).arg(pRig->undoIndex()));
    QString strWhy;
    expect(pRig->pUndo->undo(&strWhy), "S3: undo", strWhy);
    settle(pRig);
    expect(pRig->param(strNode, QStringLiteral("cavityTol")).toDouble() < 0.01, "S3: one undo puts the tolerance back to automatic", pRig->param(strNode, QStringLiteral("cavityTol")));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavcomm：通信只拦截（G6）
// ============================================================================
int scenarioCavComm(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, Layout::Comm), "rig set up (a send node upstream)");
    const QString strNode = QStringLiteral("找件");
    pRig->hoPinned = trayImage(0.0, 0.0, 3);
    expect(pRig->selectNode(strNode), "node entry selected");
    expect(expandCav(pRig), "cavity section expanded");
    settle(pRig);
    CavityPage* pCav = cavPageOf(pRig->pPage);
    if (!pCav) return 1;
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "teach clicked");
    expect(waitFor([&] { return pRig->cavities(strNode).size() == 3; }), "G6: the teach through an upstream send node wrote 3 cavities", messageOf(cavPageOf(pRig->pPage)));
    expect(pRig->pDry->nSend >= 1, "G6: the upstream send was intercepted by the dry-run checker (recorded, never live)", QString::number(pRig->pDry->nSend));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavgone：节点改名 / 删除之后，穴位区（页面 + 会话）不悬空
// 20261111 ZJH S5 评审 S2：窗口时代由窗口自己的 onFlowChanged 核对「盯着的节点没了 / 改名」；搬进模板页之后这件事由控制器重列（窗口 / 编辑器改了流程后调 refresh）。
// 这里模拟「流程被替换」：直接改方案里的流程再调 refresh（用户路径上是编辑器 applyTopology → replaceFlow → 运行画面重列模板页）
// ============================================================================
int scenarioCavGone(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, Layout::Plain), "rig set up");
    const QString strA = QStringLiteral("找件");     // 20261111 ZJH 一直留着的节点
    const QString strB = QStringLiteral("找件B");    // 20261111 ZJH 要改名 / 删除的节点
    const QString strC = QStringLiteral("找件C");    // 20261111 ZJH 改名后的名字
    pRig->hoPinned = trayImage(0.0, 0.0, 3);
    expect(pRig->selectNode(strB), "node B entry selected");
    expect(expandCav(pRig), "cavity section expanded");
    settle(pRig);
    CavityPage* pCav = cavPageOf(pRig->pPage);
    if (!pCav) return 1;
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "teach clicked on B");
    expect(waitFor([&] { return pRig->cavities(strB).size() == 3; }), "B got 3 cavities", pRig->param(strB, QStringLiteral("cavities")));
    settle(pRig);
    // ---- a. 改名：B → C（节点与边一起改）；页面重列后条目跟到新名，穴位表还是那 3 行 ----
    qv::StationDef* pSt = pRig->sol.station(QString::fromLatin1(kSt));   // 20261111 ZJH 工位
    expect(pSt != nullptr, "station found");
    if (!pSt) return 1;
    for (qv::FlowNode& n : pSt->flow.nodes) if (n.strName == strB) n.strName = strC;   // 20261111 ZJH 节点改名
    for (qv::FlowEdge& e : pSt->flow.edges) { if (e.strFrom == strB) e.strFrom = strC; if (e.strTo == strB) e.strTo = strC; }   // 20261111 ZJH 边跟着改
    pRig->pCtl->refresh();   // 20261111 ZJH 流程变了：运行画面叫模板页重列
    settle(pRig);
    bool bHasB = false, bHasC = false;   // 20261111 ZJH 清单里有没有旧名 / 新名
    for (const TemplateEntry& e : pRig->pCtl->entries().vecEntries) { if (e.strNode == strB) bHasB = true; if (e.strNode == strC) bHasC = true; }
    expect(!bHasB && bHasC, "a: after the rename the list has the new name and not the old one");
    expect(pRig->selectNode(strC), "a: the renamed node's entry can be selected");
    expect(expandCav(pRig), "a: the cavity section opens on the renamed node");
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(pCav != nullptr && tableIs(pCav, parseCavityJson(pRig->param(strC, QStringLiteral("cavities")))) && pRig->cavities(strC).size() == 3,
           "a: the table shows the renamed node's 3 cavities", pRig->param(strC, QStringLiteral("cavities")));
    // ---- b. 删除：把 C 连同它的边从流程里去掉；穴位区藏起、会话不碰没有的节点 ----
    for (qsizetype i = pSt->flow.nodes.size() - 1; i >= 0; --i) if (pSt->flow.nodes[i].strName == strC) pSt->flow.nodes.removeAt(i);
    for (qsizetype i = pSt->flow.edges.size() - 1; i >= 0; --i) if (pSt->flow.edges[i].strFrom == strC || pSt->flow.edges[i].strTo == strC) pSt->flow.edges.removeAt(i);
    pRig->pCtl->refresh();
    settle(pRig);
    bHasC = false;
    for (const TemplateEntry& e : pRig->pCtl->entries().vecEntries) if (e.strNode == strC) bHasC = true;
    expect(!bHasC, "b: after the delete the list has no entry for the node");
    const TemplateEntry* pCur = pRig->pCtl->current();   // 20261111 ZJH 此刻选中的条目（可空；不是被删的那个）
    expect(pCur == nullptr || pCur->strNode != strC, "b: the current entry is not the deleted node", pCur ? pCur->strNode : QString());
    expect(!pRig->pCtl->cavity()->busy(), "b: the cavity session is idle (no run on a node that is gone)");
    // ---- c. 别的节点照常：选 A、展开、示教，3 个穴写进方案（证明会话 / 页面没挂着已删的节点）----
    expect(pRig->selectNode(strA), "c: the other node's entry is selectable");
    expect(expandCav(pRig), "c: its cavity section opens");
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(pCav != nullptr && clickButton(pCav, QStringLiteral("在当前工作图上示教")), "c: teach clicked on A");
    expect(waitFor([&] { return pRig->cavities(strA).size() == 3; }), "c: A got 3 cavities after the other node was renamed and deleted", pRig->param(strA, QStringLiteral("cavities")));
    return g_nFails == 0 ? 0 : 1;   // 20261111 ZJH 失败数交回
}

// ============================================================================
// 20261112 ZJH 走查修复二 项 3 场景 cavwheel：右栏里的穴位部件（编号 / 起点角下拉、手填行列与容差数值框）没焦点不吃滚轮；
// 穴位表没有可滚内容（行数没超出表高）时滚轮交给外层面板
// ============================================================================
bool cavWheelAccepted(QWidget* pW) {
    const QPointF posLocal(pW->width() / 2.0, pW->height() / 2.0);   // 20261112 ZJH 控件中心（本地坐标）
    QWheelEvent ev(posLocal, pW->mapToGlobal(posLocal), QPoint(0, 0), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);   // 20261112 ZJH 向上滚一格
    ev.accept();   // 20261112 ZJH 与 Qt 派发前的缺省一致
    QApplication::sendEvent(pW, &ev);   // 20261112 ZJH 送给控件
    return ev.isAccepted();   // 20261112 ZJH 控件吃了没有
}
QString cavWheelValue(QWidget* pW) {
    if (auto* pD = qobject_cast<QDoubleSpinBox*>(pW)) return QString::number(pD->value(), 'g', 12);   // 20261112 ZJH 小数框
    if (auto* pC = qobject_cast<QComboBox*>(pW)) return QString::number(pC->currentIndex());          // 20261112 ZJH 下拉
    return QString();
}
int scenarioCavWheel(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new CavRig();
    expect(pRig->setUp(strRoot, Layout::Plain), "rig set up");
    const QString strNode = QStringLiteral("找件");   // 20261112 ZJH 被测节点
    pRig->hoPinned = trayImage(0.0, 0.0, 3);
    expect(pRig->selectNode(strNode), "node entry selected");
    expect(expandCav(pRig), "cavity section expanded");
    settle(pRig);
    CavityPage* pCav = cavPageOf(pRig->pPage);
    if (!pCav) return 1;
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "teach clicked");
    expect(waitFor([&] { return pRig->cavities(strNode).size() == 3; }), "3 cavities taught");
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    pRig->pPage->activateWindow();   // 20261112 ZJH 窗口激活：焦点才算数
    pump(100);
    // ---- 部件里的数值框与下拉：没焦点不吃、不改 ----
    int nChecked = 0, nCombo = 0, nSpin = 0;   // 20261112 ZJH 查了几个
    for (QWidget* pW : pCav->findChildren<QWidget*>()) {
        if (!(qobject_cast<QDoubleSpinBox*>(pW) || qobject_cast<QComboBox*>(pW))) continue;   // 20261112 ZJH 数值框与下拉
        if (!pW->isVisibleTo(pCav) || !pW->isEnabled()) continue;   // 20261112 ZJH 看不见 / 灰着的不会收到滚轮
        pW->clearFocus();   // 20261112 ZJH 确保没焦点
        pump(30);
        const QString strBefore = cavWheelValue(pW);   // 20261112 ZJH 送之前的值
        const bool bAccepted = cavWheelAccepted(pW);   // 20261112 ZJH 送一格滚轮
        pump(30);
        ++nChecked;
        if (qobject_cast<QComboBox*>(pW)) ++nCombo; else ++nSpin;
        expect(!bAccepted && cavWheelValue(pW) == strBefore, "3: a cavity-section spin box / combo without focus neither eats the wheel nor changes",
               QString::fromLatin1(pW->metaObject()->className()) + QLatin1Char(' ') + strBefore + QStringLiteral(" -> ") + cavWheelValue(pW) + (bAccepted ? QStringLiteral(" (eaten)") : QString()));
    }
    expect(nCombo >= 2 && nSpin >= 3, "fixture: the sweep saw the two combos and the three spin boxes", QStringLiteral("%1 combo / %2 spin").arg(nCombo).arg(nSpin));
    // ---- 手填行框：有焦点照常改 ----
    QDoubleSpinBox* pRow = spinsOf(pCav).value(0);   // 20261112 ZJH 手填的行框（部件里第一个小数框）
    expect(pRow != nullptr, "fixture: a spin box to focus");
    if (pRow) {
        pRow->setFocus(Qt::OtherFocusReason);
        pump(50);
        expect(pRow->hasFocus(), "fixture: the spin box got the focus");
        const QString strBefore = cavWheelValue(pRow);
        cavWheelAccepted(pRow);
        expect(cavWheelValue(pRow) != strBefore, "3: with the focus in it the cavity-section spin box follows the wheel", strBefore + QStringLiteral(" -> ") + cavWheelValue(pRow));
        pRow->clearFocus();
    }
    // ---- 穴位表：3 行、没有可滚内容 → 滚轮要交给外层面板（不吃）----
    QTableWidget* pTable = tableOf(pCav);
    expect(pTable != nullptr && pTable->rowCount() == 3 && pTable->verticalScrollBar()->maximum() == 0, "fixture: the cavity table has 3 rows and nothing to scroll",
           pTable ? QStringLiteral("%1 rows, max %2").arg(pTable->rowCount()).arg(pTable->verticalScrollBar()->maximum()) : QString());
    if (pTable) expect(!cavWheelAccepted(pTable->viewport()), "3: a cavity table with nothing to scroll leaves the wheel to the panel around it");
    // ---- 右栏里别的编辑器（查找期参数）同样不吃 ----
    auto* pMin = qobject_cast<QDoubleSpinBox*>(pRig->pPage->liveEditor(QStringLiteral("minScore")));   // 20261112 ZJH 最低分数数值框（若有）
    if (pMin && pMin->isEnabled() && pMin->isVisibleTo(pRig->pPage)) {
        pMin->clearFocus();
        pump(30);
        const QString strBefore = cavWheelValue(pMin);
        const bool bAccepted = cavWheelAccepted(pMin);
        expect(!bAccepted && cavWheelValue(pMin) == strBefore, "3: the min score box in the same column does not eat the wheel without focus", strBefore + QStringLiteral(" -> ") + cavWheelValue(pMin));
    }
    return g_nFails == 0 ? 0 : 1;
}

}  // namespace

// 20261111 ZJH 子进程入口（TestMain 见到 --cavity-ui-child 就调它，不进 doctest）。argv[2] = 场景，argv[3] = 根目录
int runCavityUiChild(int argc, char** argv) {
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
    QCoreApplication::setOrganizationName(QStringLiteral("QuartzCavityUiChildTest"));   // 20261111 ZJH 设置写到别处
    QCoreApplication::setApplicationName(QStringLiteral("QuartzCavityUiChildTest"));
    const QString strScenario = QString::fromLocal8Bit(argv[2]);   // 20261111 ZJH 场景名
    const QString strRoot = QString::fromLocal8Bit(argv[3]);       // 20261111 ZJH 临时根目录
    QSettings::setDefaultFormat(QSettings::IniFormat);             // 20261111 ZJH 设置一律写临时目录（不碰用户注册表）
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, strRoot + QStringLiteral("/settings"));
    quartz::foundation::Paths::setRoot(strRoot);                   // 20261111 ZJH 日志 / 审计落临时根
    quartz::foundation::LoggerConfig logCfg;
    logCfg.strDir = strRoot + QStringLiteral("/logs");
    quartz::foundation::Logger::instance().start(logCfg);
    int nRc = 91;   // 20261111 ZJH 没认得场景
    if (strScenario == QStringLiteral("cavshow")) nRc = scenarioCavShow(strRoot);
    else if (strScenario == QStringLiteral("cavteach")) nRc = scenarioCavTeach(strRoot);
    else if (strScenario == QStringLiteral("cavmerge")) nRc = scenarioCavMerge(strRoot);
    else if (strScenario == QStringLiteral("cavedit")) nRc = scenarioCavEdit(strRoot);
    else if (strScenario == QStringLiteral("cavperm")) nRc = scenarioCavPerm(strRoot);
    else if (strScenario == QStringLiteral("cavrace")) nRc = scenarioCavRace(strRoot);
    else if (strScenario == QStringLiteral("cavsrc")) nRc = scenarioCavSrc(strRoot);
    else if (strScenario == QStringLiteral("cavregion")) nRc = scenarioCavRegion(strRoot);
    else if (strScenario == QStringLiteral("cavmulti")) nRc = scenarioCavMulti(strRoot);
    else if (strScenario == QStringLiteral("cavprod")) nRc = scenarioCavProd(strRoot);
    else if (strScenario == QStringLiteral("cavtol")) nRc = scenarioCavTol(strRoot);
    else if (strScenario == QStringLiteral("cavcomm")) nRc = scenarioCavComm(strRoot);
    else if (strScenario == QStringLiteral("cavwheel")) nRc = scenarioCavWheel(strRoot);   // 20261112 ZJH 走查修复二项 3：穴位部件滚轮守卫
    else if (strScenario == QStringLiteral("cavgone")) nRc = scenarioCavGone(strRoot);   // 20261111 ZJH S5 评审 S2：节点改名 / 删除后不悬空
    else std::printf("FAIL unknown scenario\n");
    quartz::test::uiChildFinish(nRc, argv[2]);   // 20261111 ZJH 打结论行、直接终止本进程
}

namespace {
// 20261111 ZJH 父进程：起子进程跑一个场景
int runCavityUiChildProcess(const QString& strScenario, QString* pOut) {
    return quartz::test::runUiChildProcess(QStringLiteral("--cavity-ui-child"), strScenario, pOut);   // 20261111 ZJH 子进程退出码或 kUiChild* 负码
}
// 20261111 ZJH 跑一个场景并断言全过
void checkScenario(const char* szScenario) {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runCavityUiChildProcess(QString::fromLatin1(szScenario), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS ") + QString::fromLatin1(szScenario)));   // 20261111 ZJH 结论行
}
}  // namespace

TEST_CASE("S2 cavities in the template page: the cavity section shows for the three match tools and hides for a non-match entry; collapsed by default without cavities, open with cavities") {
    checkScenario("cavshow");
}

TEST_CASE("S2 cavities in the template page: teach on the current image and on the reference image (one undo step each, redo), rings exactly equal to the cavities and following the image / undo, the check text for missing / extra parts") {
    checkScenario("cavteach");
}

TEST_CASE("S2 cavities in the template page: merging new parts keeps the old numbers, relocating after a model change follows the shifted parts, each one undo step") {
    checkScenario("cavmerge");
}

TEST_CASE("S2 cavities in the template page: table edit / delete / hand add / clear / renumber / tolerance each write and undo as one step; outside changes, switching entries and a solution reset keep the table right") {
    checkScenario("cavedit");
}

TEST_CASE("S2 cavities in the template page: without permission nothing is written and the cells go back; the node vanishing during the permission box is reported") {
    checkScenario("cavperm");
}

TEST_CASE("S2 cavities in the template page: a teach in flight survives an entry change, blocks undo with a reason, is dropped when the model changed, and the controller can be destroyed under it") {
    checkScenario("cavrace");
}

TEST_CASE("S2 cavities in the template page: teaching needs the setup image, says so when there is no image / no part / no reference image") {
    checkScenario("cavsrc");
}

TEST_CASE("S2 cavities in the template page: a node inside a per-instance region cannot be taught") {
    checkScenario("cavregion");
}

TEST_CASE("S2 cavities in the template page: on a two-source station the second route's node is taught from the second route's own image") {
    checkScenario("cavmulti");
}

TEST_CASE("S2 cavities in the template page: the production-lite state hides the section and starts no session run") {
    checkScenario("cavprod");
}

TEST_CASE("S2 cavities in the template page: quick tolerance changes while the evaluation is in flight are not red, end right and merge into one undo step") {
    checkScenario("cavtol");
}

TEST_CASE("S2 cavities in the template page: the send node upstream of a taught node is intercepted by the dry-run checker") {
    checkScenario("cavcomm");
}

TEST_CASE("S5 review S2 cavities in the template page: after the node is renamed the entry and the table follow the new name; after it is deleted the cavity section and the session do not touch it and another node still teaches") {
    checkScenario("cavgone");
}

TEST_CASE("walkfix2 wheel: the cavity section's spin boxes and combos in the side column ignore the wheel without focus; a cavity table with nothing to scroll leaves the wheel to the panel") {
    checkScenario("cavwheel");
}
