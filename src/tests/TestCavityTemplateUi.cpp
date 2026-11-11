// 20261111 ZJH S2（节点设置窗口整窗退役，第二段）：分穴（穴位）搬进主界面模板页的界面用例。
// 同 TestCalcRulesPanelUi 的做法：本测试进程只有 QCoreApplication，界面在子进程里跑（自己这个 exe 带 --cavity-ui-child <场景> <根目录>，
// TestMain 拦下、不进 doctest）；子进程 offscreen、设置与日志一律写临时根目录、工程师登录、uiChildFinish 直接终止本进程收尾；父进程只看退出码与输出。
// 用例都走用户路径：点穴位部件上的按钮、改表格里的格子、拨容差框——不直接调内部函数。图用真 HALCON 的灰度匹配（内存里按参考图训，不落盘）真跑。
//
// 场景：
//   cavshow  三种匹配（形状 / 灰度 / 形变）的条目露出穴位区，训练集类的条目（差分比对）不露
//   cavteach 在当前图上示教（写参数、一步撤销、重做）、在参考图上示教、示教后图上有穴位标注、核对出结论（缺穴 / 多穴）
//   cavmerge 补新穴（原编号不乱）、归位（模型改过后穴位跟着件走）
//   cavedit  表格改一格 / 删一行 / 手填加一穴 / 清空 / 重新编号 / 改容差各自一步可撤销；外部改穴位后表格跟上；换条目再回来不丢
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
#include "Theme.h"               // 截图要套上全局样式表
#include "TemplatePage.h"        // 被测：模板页
#include "TemplatePageController.h"   // 被测：模板页控制器
#include "ToolRegistry.h"        // 注册表
#include "UndoSession.h"         // 方案会话的撤销栈

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTimer>
#include <QUndoStack>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>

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

// 20261111 ZJH 子进程的被测环境：注册表、方案、撤销栈、模板页控制器与页面
struct CavRig {
    qv::ToolRegistry registry;                     // 20261111 ZJH 插件注册表
    qv::Solution sol;                              // 20261111 ZJH 内存方案
    std::unique_ptr<UndoSession> pUndo;            // 20261111 ZJH 方案会话的撤销栈
    TemplatePageController* pCtl = nullptr;        // 20261111 ZJH 控制器（故意不释放）
    TemplatePage* pPage = nullptr;                 // 20261111 ZJH 页面（故意不释放）
    HalconCpp::HImage hoPinned;                    // 20261111 ZJH 钉住的调机图（场景改它 = 换调机图）
    QString strRef;                                // 20261111 ZJH 参考图文件
    QString strRoot;                               // 20261111 ZJH 临时根目录

    // 20261111 ZJH 搭环境：bKinds 真 = 工位里放四种工具（形状 / 灰度 / 形变 / 差分，只看露不露）；假 = 源 → 灰度匹配「找件」（真跑）加第二个灰度匹配「找件B」
    bool setUp(const QString& strRootDir, bool bKinds) {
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
        qv::FlowNode src = mk(QStringLiteral("源"), QStringLiteral("ImageSource"));   // 20261111 ZJH 相机来源的图像源
        src.params.set(QStringLiteral("source"), QStringLiteral("camera"));
        st.flow.nodes << src;
        // 20261111 ZJH 灰度匹配一个：参考图 + 模型框 + 图从「源」来
        const auto fnNcc = [this, &st](const QString& strName) {
            qv::FlowNode n = mk(strName, QStringLiteral("NccMatch"));
            n.params.set(QStringLiteral("refImage"), strRef);
            n.params.set(QStringLiteral("modelRoi"), roiBox(60.0, 260.0, 170.0, 380.0));   // 20261111 ZJH 框第 0 个件：模型中心 (115, 320)
            n.params.set(QStringLiteral("numMatches"), 1);
            n.params.set(QStringLiteral("imageFrom"), QStringLiteral("源.image"));
            st.flow.nodes << n;
            st.flow.edges << qv::FlowEdge{QStringLiteral("源"), strName};
        };
        if (bKinds) {   // 20261111 ZJH 四种工具（只看穴位区露不露）
            st.flow.nodes << mk(QStringLiteral("形状"), QStringLiteral("ShapeMatch")) << mk(QStringLiteral("形变"), QStringLiteral("DeformableMatch"))
                          << mk(QStringLiteral("差分"), QStringLiteral("VariationCompare"));
            st.flow.edges << qv::FlowEdge{QStringLiteral("源"), QStringLiteral("形状")} << qv::FlowEdge{QStringLiteral("源"), QStringLiteral("形变")}
                          << qv::FlowEdge{QStringLiteral("源"), QStringLiteral("差分")};
            fnNcc(QStringLiteral("灰度"));
        } else {        // 20261111 ZJH 两个灰度匹配
            fnNcc(QStringLiteral("找件"));
            fnNcc(QStringLiteral("找件B"));
        }
        sol.stations.push_back(st);   // 20261111 ZJH 进方案
        PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261111 ZJH 工程师（改参数）
        TemplatePageHooks h;   // 20261111 ZJH 控制器的钩子
        h.fnRecentImages = [](const QString&, int, bool) { return RecentSamples(); };   // 20261111 ZJH 没有生产图
        h.fnPermitEdit = [] { return true; };
        h.fnUser = [] { return QStringLiteral("uichild"); };
        h.strRecipesDir = strRoot;
        h.fnSetupImage = [this](const QString&) {   // 20261111 ZJH 工位的调机图：钉住的那张
            SetupImage si;
            auto pFrame = std::make_shared<quartz::abi::Frame>();
            pFrame->hoImage = hoPinned;
            si.pFrame = pFrame;
            si.eOrigin = SetupImageOrigin::Pinned;
            si.bStable = true;
            si.strLabel = QStringLiteral("调机图");
            return si;
        };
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

// 20261111 ZJH 部件里按字找按钮
QPushButton* buttonOf(QWidget* pParent, const QString& strText) {
    if (!pParent) return nullptr;   // 20261111 ZJH 没有部件
    for (QPushButton* pBtn : pParent->findChildren<QPushButton*>()) {   // 20261111 ZJH 逐个按钮
        if (pBtn->text() == strText) return pBtn;                        // 20261111 ZJH 字对上
    }
    return nullptr;   // 20261111 ZJH 没有
}

// 20261111 ZJH 穴位此刻空闲：会话没有在跑 / 排着的一轮，部件的「在当前工作图上示教」也可点（忙时它灰着）
bool cavIdle(CavRig* pRig) {
    QPushButton* pBtn = buttonOf(cavPageOf(pRig->pPage), QStringLiteral("在当前工作图上示教"));   // 20261111 ZJH 忙时它灰着
    return pBtn && pBtn->isEnabled() && !pRig->pCtl->cavity()->busy();   // 20261111 ZJH 找得到、可点、会话也空闲
}

// 20261111 ZJH 一步做完后让界面稳下来：转一会事件、等自动核对那一轮跑完
void settle(CavRig* pRig) {
    pump(150);                                          // 20261111 ZJH 让排着的同步先做
    waitFor([&] { return cavIdle(pRig); });             // 20261111 ZJH 等空闲
    pump(100);                                          // 20261111 ZJH 再转一会
}

// 20261111 ZJH 点按钮（用户路径）：按钮在、可点才点；交回点了没有
bool clickButton(QWidget* pParent, const QString& strText) {
    QPushButton* pBtn = buttonOf(pParent, strText);   // 20261111 ZJH 找按钮
    if (!pBtn || !pBtn->isEnabled() || !pBtn->isVisibleTo(pParent)) return false;   // 20261111 ZJH 没有 / 灰着 / 藏着：点不了
    pBtn->click();    // 20261111 ZJH 点
    return true;      // 20261111 ZJH 点了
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

// 20261111 ZJH 模板页大图此刻画的穴位圈个数（算子在穴位模式下每穴画一个圈，号码是文字）
int cavityRingsOnView(TemplatePage* pPage, const QString& strNode) {
    const auto pPack = pPage->strip()->view()->displayPack();   // 20261111 ZJH 此刻画的显示包
    if (!pPack) return 0;   // 20261111 ZJH 没有显示包
    int n = 0;              // 20261111 ZJH 圈的个数
    for (const quartz::abi::OverlayItem& it : pPack->overlays) {   // 20261111 ZJH 逐个图元
        if (it.strNode == strNode && it.kind == quartz::abi::OverlayKind::Circle) ++n;   // 20261111 ZJH 本节点的圈
    }
    return n;   // 20261111 ZJH 交回
}

// 20261111 ZJH 设计之外的写：直接写方案参数（外部改 cavities），并让撤销栈认下这一笔（它是栈外写入）
bool externalSet(CavRig* pRig, const QString& strNode, const QString& strKey, const QVariant& value) {
    QString strErr;   // 20261111 ZJH 写不进的原因
    const bool bOk = pRig->sol.setParam(QString::fromLatin1(kSt), strNode, strKey, value, pRig->registry, &strErr);   // 20261111 ZJH 走正规写参入口
    pRig->pUndo->acknowledge();   // 20261111 ZJH 栈认下：不当「栈外改过」清栈
    return bOk;
}

// ============================================================================
// 场景 cavshow
// ============================================================================
int scenarioCavShow(const QString& strRoot) {
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放（收尾直接终止）
    expect(pRig->setUp(strRoot, true), "rig set up (four tool kinds)");
    Theme::instance().apply(ThemeKind::Light);   // 20261111 ZJH 套上全局样式表
    // 20261111 ZJH 三种匹配的条目：穴位区露出
    for (const char* szNode : {"形状", "灰度", "形变"}) {
        const QString strNode = QString::fromUtf8(szNode);   // 20261111 ZJH 节点名
        expect(pRig->selectNode(strNode), "a: entry selected", strNode);
        CavityPage* pCav = cavPageOf(pRig->pPage);   // 20261111 ZJH 穴位部件
        expect(pCav != nullptr && pCav->isVisibleTo(pRig->pPage), "a: a match tool entry shows the cavity section", strNode);
    }
    // 20261111 ZJH 训练集类（差分比对）：规格里没有 cavities，不露
    expect(pRig->selectNode(QStringLiteral("差分")), "a: counter entry selected");
    CavityPage* pCavCounter = cavPageOf(pRig->pPage);   // 20261111 ZJH 穴位部件（有的话必须是藏着的）
    expect(pCavCounter == nullptr || !pCavCounter->isVisibleTo(pRig->pPage), "a: a non-match entry does not show the cavity section");
    // 20261111 ZJH 回到匹配条目又露出来
    expect(pRig->selectNode(QStringLiteral("灰度")), "a: back to a match entry");
    CavityPage* pCavBack = cavPageOf(pRig->pPage);   // 20261111 ZJH 穴位部件
    expect(pCavBack != nullptr && pCavBack->isVisibleTo(pRig->pPage), "a: back on a match tool the section shows again");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavteach
// ============================================================================
int scenarioCavTeach(const QString& strRoot) {
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, false), "rig set up");
    Theme::instance().apply(ThemeKind::Light);   // 20261111 ZJH 套上全局样式表
    const QString strNode = QStringLiteral("找件");   // 20261111 ZJH 被测节点
    expect(pRig->selectNode(strNode), "node entry selected");
    CavityPage* pCav = cavPageOf(pRig->pPage);   // 20261111 ZJH 穴位部件
    expect(pCav != nullptr, "cavity page found in the template page");
    if (!pCav) return 1;
    expect(pCav->isVisibleTo(pRig->pPage), "the cavity section shows on a match entry");
    // 20261111 ZJH 调机图：只放两个件、整体挪 (12, 30)——真流程没有上游定位，找到的位置就是图上的位置
    pRig->hoPinned = trayImage(12.0, 30.0, 2);

    // ---- b. 在当前图上示教：写参数、个数与位置对、表格显示；一步撤销回到示教前；重做回来 ----
    const int nIdx0 = pRig->undoIndex();   // 20261111 ZJH 示教前撤销栈的位置
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "b: teach on the current image button clicked");
    expect(waitFor([&] { return pRig->cavities(strNode).size() == 2; }), "b: teach on the current image wrote 2 cavities", pRig->param(strNode, QStringLiteral("cavities")));
    pump(100);
    const QVector<CavityPt> vecWork = {{127.0, 350.0}, {127.0, 590.0}};   // 20261111 ZJH 期望：行 115 + 12，列 320 + 30、+240
    expect(closeTo(pRig->cavities(strNode), vecWork, 3.0), "b: positions are the found ones (image coordinates, no upstream base)", pRig->param(strNode, QStringLiteral("cavities")));
    expect(pRig->param(strNode, QStringLiteral("numMatches")) == QStringLiteral("3"), "b: the search count is the cavity count + 1", pRig->param(strNode, QStringLiteral("numMatches")));
    expect(!pRig->param(strNode, QStringLiteral("cavityFp")).isEmpty(), "b: the model fingerprint is written");
    expect(tableIs(pCav, pRig->cavities(strNode)), "b: the table shows the taught cavities");
    expect(hasLabelContaining(pCav, cavityTeachText(2, false)), "b: the message says how many were taught", cavityTeachText(2, false));
    expect(pRig->undoIndex() == nIdx0 + 1, "b: exactly one undo step", QStringLiteral("%1 -> %2").arg(nIdx0).arg(pRig->undoIndex()));
    QString strWhy;   // 20261111 ZJH 撤销的原因
    expect(pRig->pUndo->undo(&strWhy), "b: undo works", strWhy);
    pump(200);
    pCav = cavPageOf(pRig->pPage);   // 20261111 ZJH 重取（页面重摆过，旧指针可能悬空）
    expect(pRig->param(strNode, QStringLiteral("cavities")).isEmpty() && pRig->param(strNode, QStringLiteral("numMatches")) == QStringLiteral("1") && pRig->undoIndex() == nIdx0,
           "b: one undo puts every key back (cavities, fingerprint, search count)", pRig->param(strNode, QStringLiteral("numMatches")));
    expect(tableIs(pCav, {}), "b: undo empties the table");
    expect(pRig->pUndo->redo(&strWhy), "b: redo works", strWhy);
    pump(200);
    pCav = cavPageOf(pRig->pPage);
    expect(closeTo(pRig->cavities(strNode), vecWork, 3.0) && tableIs(pCav, pRig->cavities(strNode)), "b: redo brings the cavities and the table back");
    expect(waitFor([&] { return cavIdle(pRig); }), "b: the auto check finished");

    // ---- c. 在参考图上示教：找到的就是参考系坐标（参考图满盘 3 个），替换原来的 ----
    pump(100);
    expect(clickButton(pCav, QStringLiteral("在参考图上示教")), "c: teach on the reference image button clicked");
    expect(waitFor([&] { return pRig->cavities(strNode).size() == 3; }), "c: teach on the reference image wrote 3 cavities", pRig->param(strNode, QStringLiteral("cavities")));
    pump(100);
    const QVector<CavityPt> vecRef = {{115.0, 320.0}, {115.0, 560.0}, {115.0, 800.0}};   // 20261111 ZJH 期望：参考图上三个件
    expect(closeTo(pRig->cavities(strNode), vecRef, 3.0), "c: positions are the reference-image ones", pRig->param(strNode, QStringLiteral("cavities")));
    expect(pRig->param(strNode, QStringLiteral("numMatches")) == QStringLiteral("4"), "c: the search count is 4", pRig->param(strNode, QStringLiteral("numMatches")));
    expect(hasLabelContaining(pCav, cavityTeachText(3, true)) && hasLabelContaining(pCav, QStringLiteral("替换了原来的 2 个")), "c: the message says 3 taught and the old 2 replaced");

    // ---- i + f. 示教后自动核对：图上画出穴位圈；结论文案与窗口同一函数出（调机图只有两个件：三穴缺一）----
    expect(waitFor([&] { return hasLabel(cavPageOf(pRig->pPage), cavityVerifyText(3, QVariantList{true, true, false}, 0)); }),
           "f: the auto check after teaching reports the missing cavity (same text function as the old window)", cavityVerifyText(3, QVariantList{true, true, false}, 0));
    expect(waitFor([&] { return cavityRingsOnView(pRig->pPage, strNode) >= 3; }), "i: the cavity rings are drawn on the image", QString::number(cavityRingsOnView(pRig->pPage, strNode)));
    if (const QString strShot = qEnvironmentVariable("QUARTZ_SHOT_DIR"); !strShot.isEmpty()) {   // 20261111 ZJH 设了就存一张样子的截图（人工看效果用，用例不依赖）
        pRig->pPage->resize(1280, 1350);   // 20261111 ZJH 拉高：右栏的穴位区整块看得全（平时右栏竖向滚动）
        pump(400);
        pRig->pPage->grab().save(strShot + QStringLiteral("/s2_cavity.png"));
    }
    // 20261111 ZJH 多一个件（四个件、三个穴）：点「核对」→ 3 个穴有料、1 个穴位外
    pRig->hoPinned = trayImage(0.0, 0.0, 4);
    pCav = cavPageOf(pRig->pPage);
    expect(clickButton(pCav, QStringLiteral("核对")), "f: the check button clicked");
    expect(waitFor([&] { return hasLabel(cavPageOf(pRig->pPage), cavityVerifyText(3, QVariantList{true, true, true}, 1)); }),
           "f: an extra part reports one outside the cavities", cavityVerifyText(3, QVariantList{true, true, true}, 1));
    // 20261111 ZJH 满盘三个件：3 个穴全有料、0 个穴位外
    pRig->hoPinned = trayImage(0.0, 0.0, 3);
    pCav = cavPageOf(pRig->pPage);
    expect(clickButton(pCav, QStringLiteral("核对")), "f: the check button clicked again");
    expect(waitFor([&] { return hasLabel(cavPageOf(pRig->pPage), cavityVerifyText(3, QVariantList{true, true, true}, 0)); }),
           "f: a full tray reports all filled", cavityVerifyText(3, QVariantList{true, true, true}, 0));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavmerge
// ============================================================================
int scenarioCavMerge(const QString& strRoot) {
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, false), "rig set up");
    Theme::instance().apply(ThemeKind::Light);   // 20261111 ZJH 套上全局样式表
    const QString strNode = QStringLiteral("找件");   // 20261111 ZJH 被测节点
    expect(pRig->selectNode(strNode), "node entry selected");
    CavityPage* pCav = cavPageOf(pRig->pPage);   // 20261111 ZJH 穴位部件
    expect(pCav != nullptr, "cavity page found in the template page");
    if (!pCav) return 1;
    // 20261111 ZJH 先在两个件的图上示教 2 个穴
    pRig->hoPinned = trayImage(0.0, 0.0, 2);
    expect(clickButton(pCav, QStringLiteral("在当前工作图上示教")), "d: teach clicked");
    expect(waitFor([&] { return pRig->cavities(strNode).size() == 2; }), "d: 2 cavities taught");
    expect(waitFor([&] { return cavIdle(pRig); }), "d: the auto check finished");
    const QVector<CavityPt> vecOld = pRig->cavities(strNode);   // 20261111 ZJH 补之前的两个穴
    pump(100);

    // ---- d. 补新穴：图上多一个件 → 3 个穴，原来两个的编号与位置不动 ----
    pRig->hoPinned = trayImage(0.0, 0.0, 3);
    pCav = cavPageOf(pRig->pPage);
    const int nIdxD = pRig->undoIndex();   // 20261111 ZJH 补之前撤销栈的位置
    expect(clickButton(pCav, QStringLiteral("补上这次找到的新件")), "d: merge clicked");
    expect(waitFor([&] { return pRig->cavities(strNode).size() == 3; }), "d: merging added one cavity", pRig->param(strNode, QStringLiteral("cavities")));
    const QVector<CavityPt> vecNew = pRig->cavities(strNode);   // 20261111 ZJH 补之后
    expect(vecNew.size() == 3 && closeTo(vecNew.mid(0, 2), vecOld, 0.02), "d: the first two cavities keep number and position", pRig->param(strNode, QStringLiteral("cavities")));
    expect(vecNew.size() == 3 && std::abs(vecNew[2].dCol - 800.0) < 3.0 && std::abs(vecNew[2].dRow - 115.0) < 3.0, "d: the new one is appended last", pRig->param(strNode, QStringLiteral("cavities")));
    expect(pRig->param(strNode, QStringLiteral("numMatches")) == QStringLiteral("4"), "d: the search count follows (cavities + 1)");
    expect(pRig->undoIndex() == nIdxD + 1, "d: merging is exactly one undo step");
    expect(hasLabelContaining(cavPageOf(pRig->pPage), QStringLiteral("补了 1 个新穴")), "d: the message says one cavity was added");
    expect(waitFor([&] { return cavIdle(pRig); }), "d: the auto check finished");
    // 20261111 ZJH 再补一次：都在已有穴上，没有新件，不写、不进栈
    pCav = cavPageOf(pRig->pPage);
    const int nIdxD2 = pRig->undoIndex();   // 20261111 ZJH 第二次补之前
    expect(clickButton(pCav, QStringLiteral("补上这次找到的新件")), "d: merge clicked again");
    expect(waitFor([&] { return hasLabelContaining(cavPageOf(pRig->pPage), QStringLiteral("没有新件可补")); }), "d: nothing new to add is said");
    expect(pRig->undoIndex() == nIdxD2 && pRig->cavities(strNode).size() == 3, "d: nothing written, no undo step");
    expect(waitFor([&] { return cavIdle(pRig); }), "d: idle again");

    // ---- e. 归位：模型框改过（模型改过）→ 提醒露出；调机图整体平移后归位 → 穴位跟着件走，编号不动，提醒消失 ----
    expect(externalSet(pRig, strNode, QStringLiteral("modelRoi"), roiBox(62.0, 262.0, 172.0, 382.0)), "e: model region changed");
    pRig->pCtl->refresh();   // 20261111 ZJH 页面按方案重读
    pump(250);
    pCav = cavPageOf(pRig->pPage);
    QLabel* pStale = pCav ? pCav->findChild<QLabel*>(QStringLiteral("cavityStale")) : nullptr;   // 20261111 ZJH 「模型改过」提醒
    expect(pStale != nullptr && pStale->isVisibleTo(pCav), "e: the model-changed reminder shows");
    pRig->hoPinned = trayImage(8.0, -10.0, 3);   // 20261111 ZJH 料盘整体挪了
    const QVector<CavityPt> vecBefore = pRig->cavities(strNode);   // 20261111 ZJH 归位前
    const int nIdxE = pRig->undoIndex();   // 20261111 ZJH 归位前撤销栈的位置
    expect(clickButton(pCav, QStringLiteral("按新模型重新归位")), "e: relocate clicked");
    const QVector<CavityPt> vecMoved = {{125.0, 312.0}, {125.0, 552.0}, {125.0, 792.0}};   // 20261111 ZJH 期望：新模型中心 (117, 322) 随件挪 (8, -10)
    expect(waitFor([&] { return closeTo(pRig->cavities(strNode), vecMoved, 4.0); }), "e: the cavities follow the shifted parts", pRig->param(strNode, QStringLiteral("cavities")));
    expect(pRig->cavities(strNode).size() == vecBefore.size(), "e: the numbering and count are unchanged");
    expect(pRig->undoIndex() == nIdxE + 1, "e: relocating is exactly one undo step");
    pump(250);
    pCav = cavPageOf(pRig->pPage);
    pStale = pCav ? pCav->findChild<QLabel*>(QStringLiteral("cavityStale")) : nullptr;
    expect(pStale != nullptr && !pStale->isVisibleTo(pCav), "e: the reminder is gone after relocating");
    expect(waitFor([&] { return cavIdle(pRig); }), "e: the auto check finished");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 cavedit
// ============================================================================
int scenarioCavEdit(const QString& strRoot) {
    auto* pRig = new CavRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, false), "rig set up");
    Theme::instance().apply(ThemeKind::Light);   // 20261111 ZJH 套上全局样式表
    const QString strNode = QStringLiteral("找件");     // 20261111 ZJH 被测节点
    const QString strOther = QStringLiteral("找件B");   // 20261111 ZJH 另一个匹配节点
    expect(pRig->selectNode(strNode), "node entry selected");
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

    // ---- g1. 表格改一格坐标 → 写入，一步可撤销 ----
    QTableWidget* pT = tableOf(pCav);   // 20261111 ZJH 表格
    expect(pT != nullptr && pT->rowCount() == 4, "g: the table has 4 rows");
    if (!pT || pT->rowCount() != 4) return 1;
    int nIdx = pRig->undoIndex();   // 20261111 ZJH 改之前
    pT->item(0, 1)->setText(QStringLiteral("120.5"));   // 20261111 ZJH 第 1 号穴的行 100 → 120.5
    settle(pRig);
    expect(std::abs(pRig->cavities(strNode).value(0).dRow - 120.5) < 0.01 && pRig->cavities(strNode).size() == 4, "g: editing a cell writes the cavity", pRig->param(strNode, QStringLiteral("cavities")));
    expect(pRig->undoIndex() == nIdx + 1, "g: the cell edit is one undo step");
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
    const QList<QDoubleSpinBox*> lstSpins = pCav->findChildren<QDoubleSpinBox*>();   // 20261111 ZJH 手填行、手填列、容差（建部件时的顺序）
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
    const QList<QDoubleSpinBox*> lstSpins2 = pCav->findChildren<QDoubleSpinBox*>();   // 20261111 ZJH 重取（页面没重建也重取一次稳妥）
    lstSpins2[0]->setValue(100.0);   // 20261111 ZJH 与 1 号穴 (100, 100) 重合
    lstSpins2[1]->setValue(100.0);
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
    const QList<QDoubleSpinBox*> lstSpins3 = pCav->findChildren<QDoubleSpinBox*>();
    nIdx = pRig->undoIndex();
    lstSpins3[2]->setValue(30.0);   // 20261111 ZJH 容差 0（自动）→ 30
    settle(pRig);
    expect(std::abs(pRig->param(strNode, QStringLiteral("cavityTol")).toDouble() - 30.0) < 0.01, "g: the tolerance is written", pRig->param(strNode, QStringLiteral("cavityTol")));
    expect(pRig->undoIndex() == nIdx + 1, "g: the tolerance edit is one undo step");
    expect(pRig->pUndo->undo(&strWhy), "g: undo the tolerance", strWhy);
    settle(pRig);
    pCav = cavPageOf(pRig->pPage);
    expect(pRig->param(strNode, QStringLiteral("cavityTol")).toDouble() < 0.01 && pCav->findChildren<QDoubleSpinBox*>()[2]->value() < 0.01, "g: undo puts the tolerance back (box too)");

    // ---- g6. 清空穴位（确认框点「是」）→ cavities 清空，一步可撤销 ----
    nIdx = pRig->undoIndex();
    QTimer::singleShot(300, [] {   // 20261111 ZJH 确认框出来后替用户点「是」
        if (auto* pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            if (QAbstractButton* pYes = pBox->button(QMessageBox::Yes)) pYes->click();
        }
    });
    expect(clickButton(pCav, QStringLiteral("清空穴位")), "g: clear clicked");
    expect(waitFor([&] { return pRig->cavities(strNode).isEmpty(); }, 8000), "g: clearing empties the cavities", pRig->param(strNode, QStringLiteral("cavities")));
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
    // 20261111 ZJH 换方案（reset）：页面不悬空、表格按新方案重读
    pRig->pCtl->reset();
    settle(pRig);
    expect(cavPageOf(pRig->pPage) != nullptr, "h: the cavity page survives a solution reset");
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
    else std::printf("FAIL unknown scenario\n");
    quartz::test::uiChildFinish(nRc, argv[2]);   // 20261111 ZJH 打结论行、直接终止本进程
}

namespace {
// 20261111 ZJH 父进程：起子进程跑一个场景
int runCavityUiChildProcess(const QString& strScenario, QString* pOut) {
    return quartz::test::runUiChildProcess(QStringLiteral("--cavity-ui-child"), strScenario, pOut);   // 20261111 ZJH 子进程退出码或 kUiChild* 负码
}
}  // namespace

TEST_CASE("S2 cavities in the template page: the cavity section shows for the three match tools (shape / gray / deformable) and hides for a non-match entry") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runCavityUiChildProcess(QStringLiteral("cavshow"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS cavshow")));   // 20261111 ZJH 结论行
}

TEST_CASE("S2 cavities in the template page: teach on the current image and on the reference image (one undo step each, redo), the cavity rings drawn on the image, the check text for missing / extra parts") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runCavityUiChildProcess(QStringLiteral("cavteach"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS cavteach")));   // 20261111 ZJH 结论行
}

TEST_CASE("S2 cavities in the template page: merging new parts keeps the old numbers, relocating after a model change follows the shifted parts, each one undo step") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runCavityUiChildProcess(QStringLiteral("cavmerge"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS cavmerge")));   // 20261111 ZJH 结论行
}

TEST_CASE("S2 cavities in the template page: table edit / delete / hand add / clear / renumber / tolerance each write and undo as one step; outside changes, switching entries and a solution reset keep the table right") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runCavityUiChildProcess(QStringLiteral("cavedit"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS cavedit")));   // 20261111 ZJH 结论行
}
