// 20261111 ZJH S3（节点设置窗口整窗退役，第三段）：模板页补齐——存 / 装模板包、标准形状、模型区体检、金字塔层滑块、多模板改名与启停、自动建议模型区、
// 建模五步主线逐项对照——这几样原来只有「节点设置」窗口里的建模页（ModelPage + 模板浏览窗）才有，搬进主界面的模板页后的界面用例。
// 同 TestCavityTemplateUi 的做法：本测试进程只有 QCoreApplication，界面在子进程里跑（自己这个 exe 带 --tplextras-ui-child <场景> <根目录>，
// TestMain 拦下、不进 doctest）；子进程 offscreen、设置与日志一律写临时根目录、工程师登录、uiChildFinish 直接终止本进程收尾；父进程只看退出码与输出。
// 用例都走用户路径：点模板页右栏上的按钮、拖金字塔层滑块、在名字框里敲回车、勾启用框；文件框与取参数的小对话框用注入钩子代替（不真弹框）。
// 图用真 HALCON 的形状匹配（renderStandardShape 合成的标准形状当夹具）真训练、真评估：训练、评估都走模板页接的真评估器（LocalTemplateEvaluator）。
//
// 场景（按任务书的项目编号）：
//   tpxbundle   1 存 / 装模板包：存出的产物齐全、装进空白同类节点后参数与文件到位、状态变已训练、评估找得到件、一步撤销；不能存时按钮灰且说原因；取消 / 坏目录不动
//   tpxshape    2 标准形状：圆、十字两种各生成并能匹配、撤销回去；取消不动
//   tpxhealth   3 模型区体检：好框正常结论、无纹理区警示结论、换图 / 改框后结论跟着变
//   tpxlevel    4 金字塔层滑块：上限 = 模型层数、切到某层显示的是那一层的轮廓、没模型时灰并说原因
//   tpxmulti    5 多模板：改名（含重名被拒）、停用 / 启用、清单显示停用、各自一步撤销；新增 / 删除（原有）
//   tpxsuggest  6 自动建议模型区：有物体的图上框出来、可撤销；建议不出来时说原因
//   tpxsteps    7 五步主线逐项对照：取图 / 框模型区 / 搜索区 / 掩模 / 训练，每个动作在主界面做得到
//   tpxperm     h 没权限与生产精简态：存 / 装 / 标准形状被拒并说原因，写类入口收起
//   tpxpermtpl  h 同上，多模板的改名 / 启停
#include <doctest/doctest.h>

#include "AppSettings.h"         // 设置写临时目录
#include "BuiltinTools.h"        // 内置流程工具（与组合根同口径）
#include "DisplayPack.h"         // 视图上画的显示包（读叠加）
#include "HalconView.h"          // 模板页的大图视图（读叠加）
#include "Logger.h"              // 子进程日志写临时目录
#include "ModelHealth.h"         // 体检（期望值由它算）
#include "ModelSuggest.h"        // 自动建议（期望值由它算）
#include "Paths.h"               // 子进程根目录
#include "PathExpand.h"          // resolveRecipePath
#include "PermGuard.h"           // 工程师登录
#include "PluginHost.h"          // 插件注册表
#include "PreviewStrip.h"        // 模板页的预览条
#include "RecipeDoc.h"           // assetPrefixOf
#include "SetupImage.h"          // 调机图（钩子交回）
#include "Solution.h"            // 内存方案
#include "StandardShape.h"       // 标准形状夹具
#include "TemplateAccess.h"      // 多模板改名 / 启停（纯逻辑）
#include "TemplateArtifacts.h"   // 逐层轮廓（期望值由它读）
#include "TemplateBundle.h"      // canExportTemplate（期望的原因文案）
#include "TemplateEval.h"        // 真评估器与评估作业
#include "TemplateList.h"        // 多模板清单的读写与校验
#include "TemplatePage.h"        // 被测：模板页
#include "TemplatePageController.h"   // 被测：模板页控制器
#include "Theme.h"               // 截图要套上全局样式表
#include "ToolRegistry.h"        // 注册表
#include "UndoSession.h"         // 方案会话的撤销栈

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QTimer>
#include <QTreeWidget>
#include <QUndoStack>
#include <algorithm>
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

constexpr const char* kSt = "T3";   // 20261111 ZJH 工位名（ASCII：命令行与日志里好认）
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
bool waitFor(const std::function<bool()>& fn, int nMs = 30000) {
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

// 20261111 ZJH 按标准形状合成一张场景图与它的模型框（亮图形暗底，形状居中；nW × nH 是画布）
bool shapeScene(const QString& strKind, double dSize, int nW, int nH, HalconCpp::HImage* pImg, QVariantMap* pRoi) {
    StandardShapeSpec spec;     // 20261111 ZJH 形状参数
    spec.strKind = strKind;     // 20261111 ZJH 形状种类
    spec.dSize = dSize;         // 20261111 ZJH 外接尺寸
    QString strErr;             // 20261111 ZJH 合成失败的原因
    return renderStandardShape(spec, nW, nH, pImg, pRoi, &strErr);   // 20261111 ZJH 合成
}

// 20261111 ZJH 方案里工位的布局（每个场景挑一种）
enum class Layout { Bundle, Multi };

// 20261111 ZJH 子进程的被测环境：注册表、方案、撤销栈、模板页控制器与页面
struct TpxRig {
    qv::ToolRegistry registry;                     // 20261111 ZJH 插件注册表
    qv::Solution sol;                              // 20261111 ZJH 内存方案
    std::unique_ptr<UndoSession> pUndo;            // 20261111 ZJH 方案会话的撤销栈
    TemplatePageController* pCtl = nullptr;        // 20261111 ZJH 控制器（故意不释放）
    TemplatePage* pPage = nullptr;                 // 20261111 ZJH 页面（故意不释放）
    HalconCpp::HImage hoPinned;                    // 20261111 ZJH 钉住的调机图（场景改它 / 点「从文件打开…」翻图 = 换调机图）
    QVariantMap roiShape;                          // 20261111 ZJH 夹具参考图上那个十字的模型框
    QString strRoot;                               // 20261111 ZJH 临时根目录
    QString strRecipes;                            // 20261111 ZJH recipes 目录（Paths::recipes）
    bool bPermit = true;                           // 20261111 ZJH 改参数权限（假 = 没权限）
    QString strPickDir;                            // 20261111 ZJH 「选模板包目录」钩子交回的目录（空 = 取消）
    int nPickCalls = 0;                            // 20261111 ZJH 选目录钩子被问了几次
    bool bPickSave = false;                        // 20261111 ZJH 最近一次选目录问的是「存」
    QString strNextFile;                           // 20261111 ZJH 「从文件打开…」选的图
    int nTrainDone = 0;                            // 20261111 ZJH trainFinished 收到几次

    // 20261111 ZJH 搭环境
    bool setUp(const QString& strRootDir, Layout layout) {
        strRoot = strRootDir;                                        // 20261111 ZJH 记下根目录
        strRecipes = quartz::foundation::Paths::recipes();           // 20261111 ZJH recipes 目录（模板包装载按它拷资产）
        QDir().mkpath(strRecipes + QStringLiteral("/assets/") + QString::fromLatin1(kSt));   // 20261111 ZJH 资产目录先建好
        qv::PluginHost host;                                         // 20261111 ZJH 插件宿主
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);   // 20261111 ZJH 真插件
        QString strBuiltinErr;                                       // 20261111 ZJH 内置工具注册的失败原因
        qv::registerBuiltinFlowTools(registry, &strBuiltinErr);      // 20261111 ZJH 内置流程工具
        HalconCpp::HImage imgRef;                                    // 20261111 ZJH 参考图（十字，居中）
        if (!shapeScene(QStringLiteral("cross"), 110.0, 480, 360, &imgRef, &roiShape)) return false;   // 20261111 ZJH 合成夹具
        hoPinned = imgRef;                                           // 20261111 ZJH 缺省调机图 = 参考图那张
        // 20261111 ZJH 写一份参考图文件、交回它相对 recipes 的路径
        const auto fnRefFile = [this, &imgRef](const QString& strName) {
            const QString strRel = QStringLiteral("assets/%1/%2.ref.png").arg(QString::fromLatin1(kSt), strName);   // 20261111 ZJH 相对路径
            imgRef.WriteImage("png", 0, (strRecipes + QLatin1Char('/') + strRel).toStdString().c_str());           // 20261111 ZJH 写盘
            return strRel;
        };
        qv::StationDef st;   // 20261111 ZJH 检测工位
        st.strName = QString::fromLatin1(kSt);
        st.strExecutor = QStringLiteral("local");   // 20261111 ZJH 本机执行
        qv::FlowNode src = mk(QStringLiteral("源"), QStringLiteral("ImageSource"));   // 20261111 ZJH 图像源
        src.params.set(QStringLiteral("source"), QStringLiteral("camera"));
        st.flow.nodes << src;
        // 20261111 ZJH 一个形状匹配节点：图从「源」来
        const auto fnShape = [&st](const QString& strName) {
            qv::FlowNode n = mk(strName, QStringLiteral("ShapeMatch"));
            n.params.set(QStringLiteral("imageFrom"), QStringLiteral("源.image"));
            st.flow.nodes << n;
            st.flow.edges << qv::FlowEdge{QStringLiteral("源"), strName};
        };
        if (layout == Layout::Bundle) {   // 20261111 ZJH 甲：已有参考图与模型框；乙：空白
            fnShape(QStringLiteral("甲"));
            fnShape(QStringLiteral("乙"));
            qv::FlowNode* pJia = st.flow.node(QStringLiteral("甲"));
            pJia->params.set(QStringLiteral("refImage"), fnRefFile(QStringLiteral("甲")));
            pJia->params.set(QStringLiteral("modelRoi"), roiShape);
        } else {   // 20261111 ZJH Multi：一个节点挂两份模板（模板A、模板B）
            fnShape(QStringLiteral("多"));
            QVector<TemplateItem> vec;   // 20261111 ZJH 两份
            for (const QString& strName : {QStringLiteral("模板A"), QStringLiteral("模板B")}) {
                TemplateItem it;
                it.strName = strName;
                it.bOn = true;
                it.strRefImage = fnRefFile(QStringLiteral("多_") + strName);
                it.roiModel = roiShape;
                vec << it;
            }
            st.flow.node(QStringLiteral("多"))->params.set(keyTemplates(), serializeTemplates(vec));
        }
        sol.stations.push_back(st);   // 20261111 ZJH 进方案
        PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261111 ZJH 工程师（改参数）
        TemplatePageHooks h;   // 20261111 ZJH 控制器的钩子
        h.fnRecentImages = [](const QString&, int, bool) { return RecentSamples(); };   // 20261111 ZJH 没有生产图
        h.fnPermitEdit = [this] { return bPermit; };
        h.fnUser = [] { return QStringLiteral("uichild"); };
        h.strRecipesDir = strRecipes;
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
        h.fnPickBundleDir = [this](bool bSave, const QString&) {   // 20261111 ZJH 选模板包目录：不弹框，交回场景给的
            ++nPickCalls;
            bPickSave = bSave;
            return strPickDir;
        };
        h.fnMakeEvaluator = [this] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<LocalTemplateEvaluator>(registry)); };   // 20261111 ZJH 真评估器
        pCtl = new TemplatePageController(sol, registry, h);   // 20261111 ZJH 故意不释放
        pUndo = std::make_unique<UndoSession>(sol);            // 20261111 ZJH 方案会话
        pCtl->setUndoSession(pUndo.get(), [] { return true; });
        QObject::connect(pCtl, &TemplatePageController::trainFinished, pCtl, [this](bool) { ++nTrainDone; });   // 20261111 ZJH 数训练结束
        pPage = new TemplatePage(pCtl);                        // 20261111 ZJH 页面
        pPage->resize(1280, 900);
        pPage->show();
        pCtl->setPreferSetupImage(true);   // 20261111 ZJH 就地做时选中先看调机图
        pCtl->refresh();                   // 20261111 ZJH 列清单
        pPage->activate();
        pump(100);
        return !pCtl->entries().vecEntries.isEmpty();
    }
    // 20261111 ZJH 选中某节点（多模板可带模板名）的条目（与点清单同一条路：控制器 select）
    bool selectEntry(const QString& strNode, const QString& strTemplate = QString()) {
        for (const TemplateEntry& e : pCtl->entries().vecEntries) {   // 20261111 ZJH 找这个节点的条目
            if (e.strNode == strNode && (strTemplate.isEmpty() || e.strTemplate == strTemplate)) {
                const bool bOk = pCtl->select(e.key());   // 20261111 ZJH 选中
                pump(300);                                // 20261111 ZJH 让右栏重建一轮
                return bOk;
            }
        }
        return false;   // 20261111 ZJH 没有这个条目
    }
    // 20261111 ZJH 方案里某节点某参数（没有 = 占位串）
    QString param(const QString& strNode, const QString& strKey) const {
        const qv::StationDef* pDef = sol.station(QString::fromLatin1(kSt));   // 20261111 ZJH 工位
        const qv::FlowNode* p = pDef ? pDef->flow.node(strNode) : nullptr;    // 20261111 ZJH 节点
        return p ? p->params.value(strKey).toString() : QStringLiteral("<no node>");
    }
    // 20261111 ZJH 方案里某节点某参数（ROI 这类 map）
    QVariantMap paramMap(const QString& strNode, const QString& strKey) const {
        const qv::StationDef* pDef = sol.station(QString::fromLatin1(kSt));
        const qv::FlowNode* p = pDef ? pDef->flow.node(strNode) : nullptr;
        return p ? p->params.value(strKey).toMap() : QVariantMap();
    }
    // 20261111 ZJH 撤销栈此刻的位置（数「多一步」）
    int undoIndex() const { return pUndo->stack()->index(); }
    // 20261111 ZJH 评估与训练都空闲
    bool idle() const { return pCtl && !pCtl->busy() && !pCtl->evalInFlight() && pCtl->ioIdle(); }
    // 20261111 ZJH 一步做完后让界面稳下来：转一会事件、等评估与训练空闲
    void settle() {
        pump(200);
        waitFor([this] { return idle(); });
        pump(200);
        waitFor([this] { return idle(); });
    }
};

// 20261111 ZJH 页面里按对象名找一个按钮
QPushButton* btnOf(TpxRig* pRig, const char* szName) { return pRig->pPage->findChild<QPushButton*>(QString::fromLatin1(szName)); }
// 20261111 ZJH 页面里按对象名找一个标签
QLabel* labelOf(TpxRig* pRig, const char* szName) { return pRig->pPage->findChild<QLabel*>(QString::fromLatin1(szName)); }

// 20261111 ZJH 一个部件此刻看得见（自己没被藏、祖先到页面都露着）
bool shown(TpxRig* pRig, const QWidget* pW) { return pW && pW->isVisibleTo(pRig->pPage); }

// 20261111 ZJH 把右栏的「更多」区展开（没展开就点开关，用户路径）；交回展开了没有
bool openExtras(TpxRig* pRig) {
    if (shown(pRig, btnOf(pRig, "tplBundleExport"))) return true;   // 20261111 ZJH 已经展开（存模板包那颗看得见）
    QPushButton* pToggle = btnOf(pRig, "tplExtrasToggle");   // 20261111 ZJH 开关
    if (!pToggle || !shown(pRig, pToggle)) return false;     // 20261111 ZJH 开关没有 / 藏着
    pToggle->click();   // 20261111 ZJH 点开
    pump(150);
    return shown(pRig, btnOf(pRig, "tplBundleExport"));
}

// 20261111 ZJH 点一个按钮（用户路径）：在、可点、看得见才点；交回点了没有
bool clickName(TpxRig* pRig, const char* szName) {
    QPushButton* pBtn = btnOf(pRig, szName);   // 20261111 ZJH 找按钮
    if (!pBtn || !pBtn->isEnabled() || !shown(pRig, pBtn)) return false;   // 20261111 ZJH 没有 / 灰着 / 藏着：点不了
    pBtn->click();   // 20261111 ZJH 点
    return true;
}

// 20261111 ZJH 点「训练」并等这一次训练结束；交回训练是否生效
bool trainByClick(TpxRig* pRig) {
    const int nBefore = pRig->nTrainDone;   // 20261111 ZJH 点之前训练结束了几次
    QPushButton* pBtn = pRig->pPage->trainButton();   // 20261111 ZJH 「训练」
    if (!pBtn || !pBtn->isEnabled()) return false;
    pBtn->click();
    const bool bDone = waitFor([&] { return pRig->nTrainDone > nBefore; }, 90000);   // 20261111 ZJH 等训练结束
    pRig->settle();   // 20261111 ZJH 训练完评估还要再跑一轮
    return bDone && pRig->pCtl->lastBacktest().value(QStringLiteral("pass")).toBool();
}

// 20261111 ZJH 等当前图上线上那份找到了件（换图 / 装入后评估重跑，lastEval 先被清空再回来）
bool waitFound(TpxRig* pRig) {
    return waitFor([&] { return pRig->pCtl->lastEval().bRan && pRig->pCtl->lastEval().bFound; }, 40000);
}

// 20261111 ZJH 体检标签此刻的字（没有 / 没露 = 空串）
QString healthText(TpxRig* pRig) {
    QLabel* p = labelOf(pRig, "tplHealth");   // 20261111 ZJH 体检标签
    return (p && shown(pRig, p)) ? p->text() : QString();
}

// 20261111 ZJH 大图此刻画的显示包里折线个数与点数合计（金字塔层用）
void polylineStats(TpxRig* pRig, int* pnItems, qsizetype* pnPts) {
    *pnItems = 0;                      // 20261111 ZJH 折线个数
    *pnPts = 0;                        // 20261111 ZJH 点数合计
    const auto pPack = pRig->pPage->strip()->view()->displayPack();   // 20261111 ZJH 此刻画的显示包
    if (!pPack) return;
    for (const quartz::abi::OverlayItem& it : pPack->overlays) {      // 20261111 ZJH 逐个图元
        if (it.kind != quartz::abi::OverlayKind::Polyline) continue;   // 20261111 ZJH 只数折线
        ++*pnItems;
        *pnPts += it.pts.size();
    }
}

// 20261111 ZJH 一层轮廓的折线个数与点数合计
void levelStats(const QVector<quartz::abi::OverlayItem>& vec, int* pnItems, qsizetype* pnPts) {
    *pnItems = 0;
    *pnPts = 0;
    for (const quartz::abi::OverlayItem& it : vec) {
        if (it.kind != quartz::abi::OverlayKind::Polyline) continue;
        ++*pnItems;
        *pnPts += it.pts.size();
    }
}

// 20261111 ZJH 在名字框里敲新名字再回车（用户路径）；交回敲了没有
bool renameByTyping(TpxRig* pRig, const QString& strNew) {
    QLineEdit* pEdit = pRig->pPage->findChild<QLineEdit*>(QStringLiteral("tplTplName"));   // 20261111 ZJH 名字框
    if (!pEdit || !pEdit->isEnabled() || !shown(pRig, pEdit)) return false;
    pEdit->setText(strNew);   // 20261111 ZJH 敲字
    QKeyEvent press(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);     // 20261111 ZJH 回车按下
    QKeyEvent release(QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier);   // 20261111 ZJH 回车抬起
    QApplication::sendEvent(pEdit, &press);
    QApplication::sendEvent(pEdit, &release);
    pump(400);   // 20261111 ZJH 写回、重列、右栏重建
    return true;
}

// 20261111 ZJH 点「启用」勾（用户路径）；交回点了没有
bool clickEnableBox(TpxRig* pRig) {
    QCheckBox* pBox = pRig->pPage->findChild<QCheckBox*>(QStringLiteral("tplTplOn"));   // 20261111 ZJH 启用勾
    if (!pBox || !pBox->isEnabled() || !shown(pRig, pBox)) return false;
    pBox->click();
    pump(400);
    return true;
}

// 20261111 ZJH 方案里多模板那串的各份
QVector<TemplateItem> tplItemsOf(TpxRig* pRig) { return parseTemplates(pRig->param(QStringLiteral("多"), keyTemplates())); }

// 20261111 ZJH 清单里某条目那一行的第一列字（没有 = 占位串）
QString listTextOf(TpxRig* pRig, const QString& strKey) {
    QTreeWidget* pTree = pRig->pPage->listWidget();   // 20261111 ZJH 清单
    if (!pTree) return QStringLiteral("<no tree>");
    for (int g = 0; g < pTree->topLevelItemCount(); ++g) {          // 20261111 ZJH 逐个组标题
        const QTreeWidgetItem* pGroup = pTree->topLevelItem(g);
        for (int i = 0; i < pGroup->childCount(); ++i) {              // 20261111 ZJH 组里逐行
            const QTreeWidgetItem* pItem = pGroup->child(i);
            if (pItem->data(0, Qt::UserRole).toString() == strKey) return pItem->text(0);   // 20261111 ZJH 键对上
        }
    }
    return QStringLiteral("<no row>");
}

// ============================================================================
// 场景 tpxbundle：存 / 装模板包（项目 1）
// ============================================================================
int scenarioBundle(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strBundle = strRoot + QStringLiteral("/bundle_out");   // 20261111 ZJH 模板包目录
    // ---- 乙：还没建过模，存模板包的按钮灰、说原因 ----
    expect(pRig->selectEntry(QStringLiteral("乙")), "blank node selected");
    expect(openExtras(pRig), "extras section expanded");
    QPushButton* pExp = btnOf(pRig, "tplBundleExport");
    QString strWhyNot;   // 20261111 ZJH 纯逻辑层给的原因
    canExportTemplate(pRig->sol, pRig->registry, QString::fromLatin1(kSt), QStringLiteral("乙"), &strWhyNot);
    expect(pExp && !pExp->isEnabled(), "1: export is grey on a node that was never modelled");
    expect(pExp && !strWhyNot.isEmpty() && pExp->toolTip().contains(strWhyNot), "1: the grey export button says why (tooltip)", pExp ? pExp->toolTip() : QString());
    QLabel* pWhy = labelOf(pRig, "tplExtrasWhy");   // 20261111 ZJH 原因行
    expect(pWhy && shown(pRig, pWhy) && pWhy->text().contains(strWhyNot), "1: the reason line under the buttons says why", pWhy ? pWhy->text() : QString("<no label>"));
    // ---- 甲：能存；存出的产物齐全 ----
    expect(pRig->selectEntry(QStringLiteral("甲")), "node 甲 selected");
    expect(openExtras(pRig), "extras still expanded");
    pExp = btnOf(pRig, "tplBundleExport");
    expect(pExp && pExp->isEnabled(), "1: export is on for a modelled node");
    pRig->strPickDir = strBundle;   // 20261111 ZJH 文件框选这个目录
    expect(clickName(pRig, "tplBundleExport"), "1: export clicked");
    pump(200);
    expect(pRig->nPickCalls == 1 && pRig->bPickSave, "1: the export asked the file box once, as a save", QString::number(pRig->nPickCalls));
    expect(QFile::exists(strBundle + QStringLiteral("/template.json")), "1: bundle has template.json");
    expect(QFile::exists(strBundle + QStringLiteral("/ref.png")), "1: bundle has ref.png");
    {
        QFile f(strBundle + QStringLiteral("/template.json"));
        QJsonObject o;
        if (f.open(QIODevice::ReadOnly)) o = QJsonDocument::fromJson(f.readAll()).object();
        expect(o.value(QStringLiteral("toolType")).toString() == QLatin1String("ShapeMatch"), "1: template.json records the tool type", QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)));
        expect(o.value(QStringLiteral("params")).toObject().contains(QStringLiteral("modelRoi")), "1: template.json carries the model box");
    }
    // ---- 取消 / 坏目录：什么都不动 ----
    expect(pRig->selectEntry(QStringLiteral("乙")), "node 乙 selected");
    expect(openExtras(pRig), "extras expanded");
    const int nIdx0 = pRig->undoIndex();   // 20261111 ZJH 装入前撤销栈位置
    pRig->strPickDir.clear();   // 20261111 ZJH 取消
    QPushButton* pImp = btnOf(pRig, "tplBundleImport");
    expect(pImp && pImp->isEnabled(), "1: import is on for a blank node");
    expect(clickName(pRig, "tplBundleImport"), "1: import clicked (cancelled in the file box)");
    pump(200);
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty() && pRig->undoIndex() == nIdx0, "1: a cancelled file box changes nothing");
    QDir().mkpath(strRoot + QStringLiteral("/not_a_bundle"));
    pRig->strPickDir = strRoot + QStringLiteral("/not_a_bundle");   // 20261111 ZJH 一个空目录
    expect(clickName(pRig, "tplBundleImport"), "1: import clicked (a folder that is no bundle)");
    pump(300);
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty() && pRig->undoIndex() == nIdx0, "1: a folder that is no bundle changes nothing");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("template.json")), "1: and the hint says what is wrong", pRig->pPage->hintShown());
    // ---- 装进空白同类节点：参数与文件到位、状态变已训练、评估找得到件 ----
    pRig->strPickDir = strBundle;
    expect(clickName(pRig, "tplBundleImport"), "1: import clicked");
    pRig->settle();
    const QString strRef = pRig->param(QStringLiteral("乙"), QStringLiteral("refImage"));   // 20261111 ZJH 装进来的参考图（相对 recipes）
    expect(!strRef.isEmpty() && QFile::exists(pRig->strRecipes + QLatin1Char('/') + strRef), "1: the reference image landed in the recipe's assets", strRef);
    expect(pRig->paramMap(QStringLiteral("乙"), QStringLiteral("modelRoi")) == pRig->roiShape, "1: the model box landed");
    expect(pRig->pCtl->pillOf(pRig->pCtl->current() ? pRig->pCtl->current()->key() : QString()) != QStringLiteral("未训练"), "1: the entry state is no longer 'untrained'",
           pRig->pCtl->pillOf(pRig->pCtl->current() ? pRig->pCtl->current()->key() : QString()));
    expect(waitFound(pRig), "1: the evaluation on the setup image finds the part with the imported template");
    expect(pRig->undoIndex() == nIdx0 + 1, "1: the import is exactly one undo step", QStringLiteral("%1 -> %2").arg(nIdx0).arg(pRig->undoIndex()));
    // ---- 一步撤销回装入前 ----
    QString strUndoWhy;
    expect(pRig->pUndo->undo(&strUndoWhy), "1: undo", strUndoWhy);
    pRig->settle();
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty(), "1: one undo puts the reference image param back", pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")));
    expect(pRig->paramMap(QStringLiteral("乙"), QStringLiteral("modelRoi")) != pRig->roiShape, "1: and the model box back");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxshape：标准形状（项目 2）
// ============================================================================
int scenarioShape(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("乙")), "blank node selected");
    expect(openExtras(pRig), "extras expanded");
    const QString strRefBefore = pRig->param(QStringLiteral("乙"), QStringLiteral("refImage"));
    const QVariantMap roiBefore = pRig->paramMap(QStringLiteral("乙"), QStringLiteral("modelRoi"));
    int nAsked = 0;   // 20261111 ZJH 取参数的小对话框被叫了几次
    QString strKind = QStringLiteral("cancel");   // 20261111 ZJH 这一次选什么（cancel = 用户点取消）
    double dSize = 100.0;
    pRig->pPage->setStandardShapeAsker([&](StandardShapeSpec* pSpec) {
        ++nAsked;
        if (strKind == QLatin1String("cancel")) return false;   // 20261111 ZJH 用户取消
        pSpec->strKind = strKind;
        pSpec->dSize = dSize;
        return true;
    });
    // ---- 取消：不动 ----
    const int nIdx0 = pRig->undoIndex();
    expect(clickName(pRig, "tplStdShape"), "2: standard shape clicked (cancelled in the small dialog)");
    pump(300);
    expect(nAsked == 1 && pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")) == strRefBefore && pRig->undoIndex() == nIdx0, "2: cancelling the small dialog changes nothing");
    // ---- 两种形状各做一遍：生成 → 训练生效 → 在另一张含同形状的图上找得到 → 撤销回去 ----
    struct Case { QString strKind; double dSize; };
    for (const Case& c : {Case{QStringLiteral("circle"), 100.0}, Case{QStringLiteral("cross"), 140.0}}) {
        strKind = c.strKind;
        dSize = c.dSize;
        pRig->hoPinned = HalconCpp::HImage();   // 20261111 ZJH 先把调机图清掉再选中：没有图时也要能做（画布自己定）
        expect(pRig->selectEntry(QStringLiteral("乙")), "blank node selected again");
        expect(openExtras(pRig), "extras expanded again");
        const int nDone0 = pRig->nTrainDone;
        const int nIdx1 = pRig->undoIndex();
        expect(clickName(pRig, "tplStdShape"), "2: standard shape clicked", c.strKind);
        expect(waitFor([&] { return pRig->nTrainDone > nDone0; }, 90000), "2: the shape template was trained", c.strKind);
        pRig->settle();
        const QString strRef = pRig->param(QStringLiteral("乙"), QStringLiteral("refImage"));
        expect(!strRef.isEmpty() && strRef != strRefBefore && QFile::exists(pRig->strRecipes + QLatin1Char('/') + strRef), "2: a reference image was generated and saved", c.strKind + QLatin1Char(' ') + strRef);
        expect(pRig->paramMap(QStringLiteral("乙"), QStringLiteral("modelRoi")) != roiBefore, "2: the model box was written", c.strKind);
        expect(pRig->pCtl->lastBacktest().value(QStringLiteral("pass")).toBool(), "2: the backtest passed", c.strKind);
        // 20261111 ZJH 换一张画布不同、含同形状的图当调机图：模板能在它上面找到件
        HalconCpp::HImage imgOther;
        QVariantMap roiOther;
        expect(shapeScene(c.strKind, c.dSize, 640, 480, &imgOther, &roiOther), "fixture for the other image", c.strKind);
        pRig->hoPinned = imgOther;
        pRig->pCtl->setImageSource(TplImageSource::Current);
        expect(waitFound(pRig), "2: the generated template is usable for matching on another image with the same shape", c.strKind);
        // 20261111 ZJH 撤销：参数回到生成之前
        QString strWhy;
        int nUndone = 0;   // 20261111 ZJH 撤了几步才回到生成之前
        while (pRig->undoIndex() > nIdx1 && nUndone < 4) {
            if (!pRig->pUndo->undo(&strWhy)) break;
            ++nUndone;
            pRig->settle();
        }
        expect(pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")) == strRefBefore, "2: undo puts the reference image param back", c.strKind + QLatin1Char(' ') + strWhy);
        expect(pRig->paramMap(QStringLiteral("乙"), QStringLiteral("modelRoi")) == roiBefore, "2: undo puts the model box param back", c.strKind);
        expect(nUndone <= 2, "2: at most the draft step and the training step to undo", QString::number(nUndone));
        pRig->pCtl->discardDraft();   // 20261111 ZJH 草稿框（撤销放回的）丢掉，下一轮从干净的开始
    }
    // ---- 真弹出的取参数小对话框（不注入）：选圆环、点确定 → 生成并训练；十字 / 圆 / 圆环三种都覆盖到 ----
    pRig->pPage->setStandardShapeAsker(nullptr);   // 20261111 ZJH 回到缺省：真弹 QDialog
    pRig->hoPinned = HalconCpp::HImage();
    expect(pRig->selectEntry(QStringLiteral("乙")), "blank node selected for the real dialog");
    expect(openExtras(pRig), "extras expanded for the real dialog");
    bool bDialogSeen = false;   // 20261111 ZJH 对话框真弹出来过
    QTimer::singleShot(300, [&bDialogSeen] {   // 20261111 ZJH 模态框开着时（click 里的 exec）由这一拍替「用户」选好、点确定
        QDialog* pDlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!pDlg) return;
        bDialogSeen = true;
        const QList<QComboBox*> lstCombos = pDlg->findChildren<QComboBox*>();   // 20261111 ZJH 第一个是形状下拉
        if (!lstCombos.isEmpty()) lstCombos.first()->setCurrentIndex(std::max(0, lstCombos.first()->findData(QStringLiteral("ring"))));
        pDlg->accept();   // 20261111 ZJH 点确定
    });
    const int nDoneD = pRig->nTrainDone;
    expect(clickName(pRig, "tplStdShape"), "2: standard shape clicked (real dialog)");
    expect(bDialogSeen, "2: the small dialog really popped up");
    expect(waitFor([&] { return pRig->nTrainDone > nDoneD; }, 90000), "2: the ring template chosen in the real dialog was trained");
    pRig->settle();
    expect(!pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty(), "2: the ring's reference image was written");
    HalconCpp::HImage imgRing;
    QVariantMap roiRing;
    StandardShapeSpec specRing;   // 20261111 ZJH 对话框缺省的圆环：外接 120 px、内径比例 0.5、亮图形暗底
    specRing.strKind = QStringLiteral("ring");
    QString strRingErr;
    expect(renderStandardShape(specRing, 640, 480, &imgRing, &roiRing, &strRingErr), "fixture: a ring image");
    pRig->hoPinned = imgRing;
    pRig->pCtl->setImageSource(TplImageSource::Current);
    expect(waitFound(pRig), "2: the ring template made through the real dialog finds a ring");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxhealth：模型区体检（项目 3）
// ============================================================================
int scenarioHealth(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("乙")), "blank node selected");
    expect(healthText(pRig).isEmpty(), "3: no health line while no model box was drawn", healthText(pRig));
    // ---- 好框：十字外扩一圈 ----
    pRig->pCtl->onRoiDrawn(pRig->roiShape);
    pRig->settle();
    ModelHealth hGood = checkModelRoi(pRig->hoPinned, pRig->roiShape);   // 20261111 ZJH 期望：纯逻辑层对这张图这个框的结论
    expect(hGood.bValid && !hGood.bWarn, "fixture: the cross box is healthy", hGood.strVerdict);
    expect(!healthText(pRig).isEmpty() && healthText(pRig).contains(hGood.strVerdict), "3: a good box shows the normal verdict", healthText(pRig));
    QLabel* pLab = labelOf(pRig, "tplHealth");
    expect(pLab && pLab->property("level").toInt() != 2, "3: the normal verdict is not in the warning colour", pLab ? pLab->property("level").toString() : QString());
    // ---- 框挪到无纹理的角落：警示 ----
    const QVariantMap roiFlat{{"r1", 10.0}, {"c1", 10.0}, {"r2", 70.0}, {"c2", 70.0}};
    pRig->pCtl->onRoiDrawn(roiFlat);
    pRig->settle();
    ModelHealth hFlat = checkModelRoi(pRig->hoPinned, roiFlat);
    expect(hFlat.bValid && hFlat.bWarn, "fixture: the corner box is flagged by the pure check", hFlat.strVerdict);
    expect(healthText(pRig).contains(hFlat.strVerdict), "3: a box on a flat area shows the warning verdict", healthText(pRig));
    pLab = labelOf(pRig, "tplHealth");
    expect(pLab && pLab->property("level").toInt() == 2, "3: the warning verdict is in the warning colour", pLab ? pLab->property("level").toString() : QString());
    // ---- 改回好框：结论跟着变回来 ----
    pRig->pCtl->onRoiDrawn(pRig->roiShape);
    pRig->settle();
    expect(healthText(pRig).contains(hGood.strVerdict), "3: moving the box back brings the normal verdict back", healthText(pRig));
    // ---- 换图：同一个框落在另一张图的空白处，结论变警示 ----
    HalconCpp::HImage imgBig;
    QVariantMap roiBig;
    expect(shapeScene(QStringLiteral("cross"), 110.0, 900, 800, &imgBig, &roiBig), "fixture: a bigger canvas");
    pRig->hoPinned = imgBig;   // 20261111 ZJH 十字挪到 (400, 450)，原来的框落在空白上
    pRig->pCtl->setImageSource(TplImageSource::Current);
    pRig->settle();
    ModelHealth hMoved = checkModelRoi(imgBig, pRig->roiShape);
    expect(hMoved.bValid && hMoved.bWarn, "fixture: the same box on the bigger canvas is on flat ground", hMoved.strVerdict);
    expect(healthText(pRig).contains(hMoved.strVerdict), "3: after changing the image the verdict follows the new image", healthText(pRig));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxlevel：金字塔层滑块（项目 4）
// ============================================================================
int scenarioLevel(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    // ---- 没有模型（乙还没训练）：滑块灰、说原因 ----
    expect(pRig->selectEntry(QStringLiteral("乙")), "blank node selected");
    expect(openExtras(pRig), "extras expanded");
    QSlider* pSlider = pRig->pPage->findChild<QSlider*>(QStringLiteral("tplLevelSlider"));
    QLabel* pLabel = labelOf(pRig, "tplLevelLabel");
    expect(pSlider && pLabel && shown(pRig, pSlider) && !pSlider->isEnabled(), "4: the level slider is grey when there is no model");
    expect(pLabel && !pLabel->text().isEmpty() && pLabel->text().contains(QStringLiteral("金字塔")), "4: and the label says why", pLabel ? pLabel->text() : QString());
    // ---- 训练出模型 ----
    pRig->pCtl->onRoiDrawn(pRig->roiShape);
    expect(trainByClick(pRig), "node trained (real backtest)");
    expect(pRig->selectEntry(QStringLiteral("乙")), "node reselected");
    expect(openExtras(pRig), "extras expanded");
    const QString strRef = pRig->param(QStringLiteral("乙"), QStringLiteral("refImage"));
    const QString strStem = stripLastExtension(quartz::abi::resolveRecipePath(strRef));   // 20261111 ZJH 模型资产主干名
    QString strErr;
    const QVector<QVector<quartz::abi::OverlayItem>> vecLevels = loadModelContoursByLevel(strStem, &strErr);   // 20261111 ZJH 期望：窗口里那份读法
    expect(vecLevels.size() >= 2, "fixture: the trained model has at least two pyramid levels", QStringLiteral("%1 %2").arg(vecLevels.size()).arg(strErr));
    pSlider = pRig->pPage->findChild<QSlider*>(QStringLiteral("tplLevelSlider"));
    pLabel = labelOf(pRig, "tplLevelLabel");
    expect(pSlider && pSlider->isEnabled(), "4: the level slider is on after training");
    expect(pSlider && pSlider->minimum() == 0 && pSlider->maximum() == vecLevels.size(), "4: the slider's top is the model's real number of levels",
           pSlider ? QStringLiteral("%1 vs %2").arg(pSlider->maximum()).arg(vecLevels.size()) : QString());
    if (!pSlider || vecLevels.size() < 2) return 1;
    // ---- 拖到各层：显示的是那一层的轮廓 ----
    for (int n : {1, int(vecLevels.size())}) {
        pSlider->setValue(n);
        pump(300);
        int nItems = 0;
        qsizetype nPts = 0;
        polylineStats(pRig, &nItems, &nPts);
        int nWantItems = 0;
        qsizetype nWantPts = 0;
        levelStats(vecLevels.at(n - 1), &nWantItems, &nWantPts);
        expect(nItems == nWantItems && nPts == nWantPts, "4: the drawn contours are exactly that level's contours",
               QStringLiteral("level %1: %2/%3 items/points, want %4/%5").arg(n).arg(nItems).arg(nPts).arg(nWantItems).arg(nWantPts));
        pLabel = labelOf(pRig, "tplLevelLabel");
        expect(pLabel && pLabel->text().contains(QStringLiteral("第 %1 层").arg(n)), "4: the label names the level", pLabel ? pLabel->text() : QString());
    }
    // 20261111 ZJH 顶层与第 1 层的轮廓点数不同（金字塔越往上越稀）——证明真的在换层
    int nItems1 = 0, nItemsTop = 0;
    qsizetype nPts1 = 0, nPtsTop = 0;
    levelStats(vecLevels.first(), &nItems1, &nPts1);
    levelStats(vecLevels.last(), &nItemsTop, &nPtsTop);
    expect(nPts1 != nPtsTop, "fixture: level 1 and the top level differ in points", QStringLiteral("%1 vs %2").arg(nPts1).arg(nPtsTop));
    // ---- 拉回 0 = 全部：回到平常的画面 ----
    pSlider->setValue(0);
    pump(300);
    pLabel = labelOf(pRig, "tplLevelLabel");
    expect(pLabel && pLabel->text().contains(QStringLiteral("全部")), "4: back to 'all' at 0", pLabel ? pLabel->text() : QString());
    // ---- 换条目再回来：层复位到全部 ----
    pSlider->setValue(1);
    pump(200);
    expect(pRig->selectEntry(QStringLiteral("甲")), "other node selected");
    expect(pRig->selectEntry(QStringLiteral("乙")), "back to the trained node");
    expect(openExtras(pRig), "extras expanded");
    pSlider = pRig->pPage->findChild<QSlider*>(QStringLiteral("tplLevelSlider"));
    expect(pSlider && pSlider->value() == 0, "4: switching entries resets the level view to 'all'", pSlider ? QString::number(pSlider->value()) : QString());
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxmulti：多模板改名 / 启停 / 新增 / 删除（项目 5）
// ============================================================================
int scenarioMulti(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    expect(pRig->pCtl->entries().vecEntries.size() == 2, "two template entries listed", QString::number(pRig->pCtl->entries().vecEntries.size()));
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    QLineEdit* pEdit = pRig->pPage->findChild<QLineEdit*>(QStringLiteral("tplTplName"));
    QCheckBox* pOn = pRig->pPage->findChild<QCheckBox*>(QStringLiteral("tplTplOn"));
    expect(pEdit && shown(pRig, pEdit) && pEdit->text() == QStringLiteral("模板A"), "5: the name box shows the template's name", pEdit ? pEdit->text() : QString());
    expect(pOn && shown(pRig, pOn) && pOn->isChecked(), "5: the enable box is ticked");
    // ---- 多模板的某一份：存 / 装模板包灰着并说原因（模板包只存节点级的那一份）----
    expect(openExtras(pRig), "5: extras expanded on a multi-template entry");
    QPushButton* pExpM = btnOf(pRig, "tplBundleExport");
    QPushButton* pImpM = btnOf(pRig, "tplBundleImport");
    expect(pExpM && !pExpM->isEnabled() && pExpM->toolTip().contains(QStringLiteral("多模板")), "5: export is grey on one template of a multi-template node, with the reason", pExpM ? pExpM->toolTip() : QString());
    expect(pImpM && !pImpM->isEnabled() && pImpM->toolTip().contains(QStringLiteral("多模板")), "5: so is import");
    // ---- 改名 ----
    const int nIdx0 = pRig->undoIndex();
    expect(renameByTyping(pRig, QStringLiteral("新甲")), "5: rename typed");
    QVector<TemplateItem> vec = tplItemsOf(pRig);
    expect(vec.size() == 2 && vec[0].strName == QStringLiteral("新甲") && vec[1].strName == QStringLiteral("模板B"), "5: the template list has the new name", vec.isEmpty() ? QString() : vec[0].strName);
    expect(vec.size() == 2 && vec[0].bOn && vec[1].bOn && vec[0].strRefImage.contains(QStringLiteral("模板A")), "5: rename touches nothing but the name");
    expect(pRig->undoIndex() == nIdx0 + 1, "5: rename is one undo step", QStringLiteral("%1 -> %2").arg(nIdx0).arg(pRig->undoIndex()));
    expect(pRig->pCtl->current() && pRig->pCtl->current()->strTemplate == QStringLiteral("新甲"), "5: the selection followed the renamed entry");
    expect(listTextOf(pRig, QString::fromLatin1(kSt) + QStringLiteral("/多#新甲")).contains(QStringLiteral("新甲")), "5: the list row shows the new name", listTextOf(pRig, QString::fromLatin1(kSt) + QStringLiteral("/多#新甲")));
    // ---- 重名被拒 ----
    const int nIdx1 = pRig->undoIndex();
    expect(renameByTyping(pRig, QStringLiteral("模板B")), "5: duplicate name typed");
    vec = tplItemsOf(pRig);
    QVector<TemplateItem> vecDup = vec;   // 20261111 ZJH 期望的拒绝原因：照纯逻辑层的校验
    if (!vecDup.isEmpty()) vecDup[0].strName = QStringLiteral("模板B");
    QString strDupWhy;
    validateList(vecDup, &strDupWhy);
    expect(vec.size() == 2 && vec[0].strName == QStringLiteral("新甲"), "5: a duplicate name is refused (list unchanged)");
    expect(pRig->undoIndex() == nIdx1, "5: and records no undo step");
    expect(!strDupWhy.isEmpty() && pRig->pPage->hintShown().contains(strDupWhy), "5: and the hint says why", pRig->pPage->hintShown());
    pEdit = pRig->pPage->findChild<QLineEdit*>(QStringLiteral("tplTplName"));
    expect(pEdit && pEdit->text() == QStringLiteral("新甲"), "5: and the name box goes back to the real name", pEdit ? pEdit->text() : QString());
    // ---- 空名 / 保留词被拒 ----
    expect(renameByTyping(pRig, QStringLiteral("   ")), "5: blank name typed");
    expect(tplItemsOf(pRig).value(0).strName == QStringLiteral("新甲") && pRig->undoIndex() == nIdx1, "5: a blank name is refused");
    expect(renameByTyping(pRig, QStringLiteral("all")), "5: reserved word typed");
    expect(tplItemsOf(pRig).value(0).strName == QStringLiteral("新甲") && pRig->undoIndex() == nIdx1, "5: a reserved word is refused");
    // ---- 改名一步撤销 ----
    QString strWhy;
    expect(pRig->pUndo->undo(&strWhy), "5: undo the rename", strWhy);
    pRig->settle();
    expect(tplItemsOf(pRig).value(0).strName == QStringLiteral("模板A"), "5: one undo brings the old name back", tplItemsOf(pRig).value(0).strName);
    // ---- 停用 / 启用 ----
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected again");
    const QString strKeyA = QString::fromLatin1(kSt) + QStringLiteral("/多#模板A");
    const int nIdx2 = pRig->undoIndex();
    expect(clickEnableBox(pRig), "5: enable box clicked (off)");
    vec = tplItemsOf(pRig);
    expect(vec.size() == 2 && !vec[0].bOn && vec[1].bOn, "5: A is disabled, B is not", vec.isEmpty() ? QString() : QString::number(vec[0].bOn));
    expect(pRig->undoIndex() == nIdx2 + 1, "5: disabling is one undo step");
    expect(listTextOf(pRig, strKeyA).contains(QStringLiteral("停用")), "5: the list shows the disabled mark", listTextOf(pRig, strKeyA));
    expect(!listTextOf(pRig, QString::fromLatin1(kSt) + QStringLiteral("/多#模板B")).contains(QStringLiteral("停用")), "5: and only on A");
    pOn = pRig->pPage->findChild<QCheckBox*>(QStringLiteral("tplTplOn"));
    expect(pOn && !pOn->isChecked(), "5: the enable box shows unticked");
    expect(clickEnableBox(pRig), "5: enable box clicked (on again)");
    vec = tplItemsOf(pRig);
    expect(vec.size() == 2 && vec[0].bOn, "5: A is enabled again");
    expect(pRig->undoIndex() == nIdx2 + 2, "5: enabling is its own undo step");
    expect(!listTextOf(pRig, strKeyA).contains(QStringLiteral("停用")), "5: the disabled mark is gone", listTextOf(pRig, strKeyA));
    expect(pRig->pUndo->undo(&strWhy), "5: undo the enabling", strWhy);
    pRig->settle();
    expect(!tplItemsOf(pRig).value(0).bOn, "5: undo of the enabling puts it back to disabled");
    expect(pRig->pUndo->undo(&strWhy), "5: undo the disabling", strWhy);
    pRig->settle();
    expect(tplItemsOf(pRig).value(0).bOn, "5: undo of the disabling puts it back to enabled");
    // ---- 新增 / 删除（原有入口：核对仍在）----
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected for add / remove");
    QPushButton* pAdd = nullptr;   // 20261111 ZJH 按字找「新增模板」
    for (QPushButton* p : pRig->pPage->findChildren<QPushButton*>()) {
        if (p->text() == QStringLiteral("新增模板")) pAdd = p;
    }
    expect(pAdd && pAdd->isEnabled(), "5: the add-template button is on");
    if (pAdd) pAdd->click();
    pump(400);
    expect(tplItemsOf(pRig).size() == 3, "5: add made a third template", QString::number(tplItemsOf(pRig).size()));
    QPushButton* pDel = pRig->pPage->removeButton();
    expect(pDel && pDel->isEnabled(), "5: the remove-template button is on for a template");
    if (pDel) { pDel->click(); pump(100); pDel->click(); pump(400); }   // 20261111 ZJH 第一下进待确认、第二下才删
    expect(tplItemsOf(pRig).size() == 2, "5: remove (confirmed by a second click) took it away", QString::number(tplItemsOf(pRig).size()));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxsuggest：自动建议模型区（项目 6）
// ============================================================================
int scenarioSuggest(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    HalconCpp::HImage imgObj;
    QVariantMap roiObj;
    expect(shapeScene(QStringLiteral("cross"), 110.0, 640, 480, &imgObj, &roiObj), "fixture: an image with one obvious part");
    pRig->hoPinned = imgObj;
    expect(pRig->selectEntry(QStringLiteral("乙")), "blank node selected");
    QPushButton* pBtn = btnOf(pRig, "tplSuggest");
    expect(pBtn && shown(pRig, pBtn) && pBtn->isEnabled(), "6: the auto-suggest button is on for a template entry with an image");
    const RoiSuggestion sug = suggestModelRoi(imgObj);   // 20261111 ZJH 期望：纯逻辑层的建议
    expect(sug.bValid, "fixture: the pure suggestion works on the fixture", sug.strWhy);
    const int nIdx0 = pRig->undoIndex();
    expect(clickName(pRig, "tplSuggest"), "6: suggest clicked");
    pRig->settle();
    expect(pRig->pCtl->draft().bRoi, "6: the suggested box went into the draft");
    expect(pRig->pCtl->draft().roi == sug.roi, "6: and it is the suggestion the pure function gives");
    const double dMidR = 0.5 * (pRig->pCtl->draft().roi.value(QStringLiteral("r1")).toDouble() + pRig->pCtl->draft().roi.value(QStringLiteral("r2")).toDouble());
    const double dMidC = 0.5 * (pRig->pCtl->draft().roi.value(QStringLiteral("c1")).toDouble() + pRig->pCtl->draft().roi.value(QStringLiteral("c2")).toDouble());
    expect(std::abs(dMidR - 240.0) < 40.0 && std::abs(dMidC - 320.0) < 40.0, "6: the box sits on the part", QStringLiteral("%1,%2").arg(dMidR).arg(dMidC));
    expect(pRig->pCtl->pillOf(pRig->pCtl->current()->key()) == QStringLiteral("已改未训练"), "6: the entry shows 'changed, not trained'", pRig->pCtl->pillOf(pRig->pCtl->current()->key()));
    expect(pRig->undoIndex() == nIdx0 + 1, "6: the suggestion is one undo step", QStringLiteral("%1 -> %2").arg(nIdx0).arg(pRig->undoIndex()));
    expect(pRig->pPage->hintShown().contains(sug.strWhy), "6: the hint says where the box came from", pRig->pPage->hintShown());
    QString strWhy;
    expect(pRig->pUndo->undo(&strWhy), "6: undo", strWhy);
    pRig->settle();
    expect(!pRig->pCtl->draft().dirty(), "6: one undo takes the suggested box back out of the draft");
    // ---- 建议不出来：说原因、不动画面 ----
    HalconCpp::HImage imgFlat;
    imgFlat.GenImageConst("byte", 640, 480);
    imgFlat = imgFlat.ScaleImage(0.0, 60.0);   // 20261111 ZJH 一张全平的图：猜不出
    const RoiSuggestion sugFlat = suggestModelRoi(imgFlat);
    expect(!sugFlat.bValid && !sugFlat.strWhy.isEmpty(), "fixture: a flat image gives no suggestion", sugFlat.strWhy);
    pRig->hoPinned = imgFlat;
    pRig->pCtl->setImageSource(TplImageSource::Current);
    pRig->settle();
    const int nIdx1 = pRig->undoIndex();
    expect(clickName(pRig, "tplSuggest"), "6: suggest clicked on the flat image");
    pRig->settle();
    expect(!pRig->pCtl->draft().bRoi && pRig->undoIndex() == nIdx1, "6: no suggestion changes nothing");
    expect(pRig->pPage->hintShown().contains(sugFlat.strWhy), "6: and the hint says why there is none", pRig->pPage->hintShown());
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxsteps：建模五步主线逐项对照（项目 7）：取图 / 框模型区 / 定搜索范围 / 挡掉不要的地方 / 完成建模，每个动作在主界面做得到
// ============================================================================
int scenarioSteps(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("乙")), "blank node selected");
    // ---- ① 取一张工作图：图像来源（当前帧 / 调机图）与「从文件打开…」 ----
    QComboBox* pSrc = pRig->pPage->sourceCombo();
    expect(pSrc && pSrc->isEnabled() && pSrc->findText(QStringLiteral("当前帧")) >= 0, "7-image: the image source offers the current frame");
    expect(pRig->pCtl->image().IsInitialized() && pRig->pPage->imageShown().contains(QStringLiteral("调机图")), "7-image: the setup image is on the big picture", pRig->pPage->imageShown());
    HalconCpp::HImage imgFile;
    QVariantMap roiFile;
    expect(shapeScene(QStringLiteral("circle"), 90.0, 500, 400, &imgFile, &roiFile), "fixture: another image");
    const QString strFile = strRoot + QStringLiteral("/other.png");
    imgFile.WriteImage("png", 0, strFile.toStdString().c_str());
    pRig->strNextFile = strFile;
    expect(pRig->pPage->openFileButton() && pRig->pPage->openFileButton()->isEnabled(), "7-image: the open-file button is on");
    if (pRig->pPage->openFileButton()) pRig->pPage->openFileButton()->click();
    pRig->settle();
    expect(pRig->hoPinned.IsInitialized() && pRig->pCtl->image().IsInitialized() && pRig->pCtl->image().Width().L() == 500, "7-image: opening a file swaps the working image", QString::number(pRig->pCtl->image().IsInitialized() ? static_cast<int>(pRig->pCtl->image().Width().L()) : -1));
    // ---- ② 框出模型区：重新框 + 取样 + 自动建议 + 手柄 ----
    expect(pRig->pPage->redrawButton() && pRig->pPage->redrawButton()->isEnabled(), "7-model: the redraw button is on");
    expect(pRig->pPage->toolButton(TplTool::Box) && pRig->pPage->toolButton(TplTool::Box)->isEnabled(), "7-model: the model box tool is on");
    expect(pRig->pPage->touchButton() && shown(pRig, pRig->pPage->touchButton()), "7-model: the touch-to-box button is there");
    pRig->pCtl->onRoiDrawn(roiFile);   // 20261111 ZJH 视图的 roiDrawn 走的就是这一条
    pRig->settle();
    expect(pRig->pCtl->draft().bRoi && pRig->pCtl->displayRoi() == roiFile, "7-model: a drawn box lands in the draft");
    // ---- ③ 定搜索范围：「搜索框」工具，画了马上生效、一步撤销 ----
    QPushButton* pSearch = pRig->pPage->toolButton(TplTool::Search);
    expect(pSearch && shown(pRig, pSearch) && pSearch->isEnabled(), "7-search: the search box tool is there and on");
    if (pSearch) pSearch->click();
    pump(200);
    expect(pRig->pCtl->tool() == TplTool::Search, "7-search: clicking it switches the tool");
    const int nIdxS = pRig->undoIndex();
    const QVariantMap roiSearch{{"r1", 50.0}, {"c1", 60.0}, {"r2", 300.0}, {"c2", 420.0}};
    expect(pRig->pCtl->setSearchBox(roiSearch), "7-search: a search box can be set");
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("searchMode")) == QStringLiteral("roi") && pRig->paramMap(QStringLiteral("乙"), QStringLiteral("searchRoi")) == roiSearch, "7-search: it takes effect at once (no training needed)");
    expect(pRig->undoIndex() == nIdxS + 1, "7-search: as one undo step");
    // ---- ④ 挡掉不要的地方：掩模工具与涂抹条 ----
    QPushButton* pMask = pRig->pPage->toolButton(TplTool::Mask);
    expect(pMask && shown(pRig, pMask) && pMask->isEnabled(), "7-mask: the mask tool is there and on");
    if (pMask) pMask->click();
    pump(300);
    expect(pRig->pPage->maskBarShown(), "7-mask: clicking it opens the paint bar");
    // ---- ⑤ 完成建模：「训练」，参考图存下来、状态变已训练 ----
    QPushButton* pBox = pRig->pPage->toolButton(TplTool::Box);
    if (pBox) pBox->click();
    pump(300);
    expect(trainByClick(pRig), "7-commit: the train button trains the template (the working image becomes the reference image)");
    const QString strRef = pRig->param(QStringLiteral("乙"), QStringLiteral("refImage"));
    expect(!strRef.isEmpty() && QFile::exists(pRig->strRecipes + QLatin1Char('/') + strRef), "7-commit: the reference image was saved", strRef);
    const QString strPill = pRig->pCtl->current() ? pRig->pCtl->pillOf(pRig->pCtl->current()->key()) : QString();
    expect(strPill.startsWith(QLatin1Char('v')), "7-commit: the entry shows a version", strPill);
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxperm：没权限与生产精简态——存 / 装 / 标准形状（h）
// ============================================================================
int scenarioPerm(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    // 20261111 ZJH 先存一份模板包备用（有权限时）
    const QString strBundle = strRoot + QStringLiteral("/bundle_out");
    expect(pRig->selectEntry(QStringLiteral("甲")), "node 甲 selected");
    expect(openExtras(pRig), "extras expanded");
    pRig->strPickDir = strBundle;
    expect(clickName(pRig, "tplBundleExport"), "export clicked");
    pump(200);
    expect(QFile::exists(strBundle + QStringLiteral("/template.json")), "bundle made");
    // ---- 没权限：装 / 标准形状被拒并说原因 ----
    expect(pRig->selectEntry(QStringLiteral("乙")), "blank node selected");
    expect(openExtras(pRig), "extras expanded");
    pRig->bPermit = false;
    const int nIdx0 = pRig->undoIndex();
    int nAsked = 0;
    pRig->pPage->setStandardShapeAsker([&](StandardShapeSpec* pSpec) { ++nAsked; pSpec->strKind = QStringLiteral("circle"); pSpec->dSize = 100.0; return true; });
    expect(clickName(pRig, "tplBundleImport"), "h: import clicked without permission");
    pRig->settle();
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty() && pRig->undoIndex() == nIdx0, "h: import without permission writes nothing");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("权限")), "h: and the hint says no permission", pRig->pPage->hintShown());
    pRig->pPage->setStandardShapeAsker([&](StandardShapeSpec* pSpec) { ++nAsked; pSpec->strKind = QStringLiteral("circle"); pSpec->dSize = 100.0; return true; });
    expect(clickName(pRig, "tplStdShape"), "h: standard shape clicked without permission");
    pRig->settle();
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty() && pRig->undoIndex() == nIdx0 && !pRig->pCtl->draft().dirty(), "h: standard shape without permission writes nothing and leaves no draft");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("权限")), "h: and says no permission", pRig->pPage->hintShown());
    // ---- 生产精简态：写类入口收起 ----
    pRig->bPermit = true;
    pRig->pPage->setProductionMode(true, QString::fromLatin1(kSt));
    pump(400);
    QWidget* pBox = pRig->pPage->findChild<QWidget*>(QStringLiteral("tplExtrasBox"));
    expect(!shown(pRig, pBox), "h: the extras section is hidden in the production-lite state");
    QPushButton* pSug = btnOf(pRig, "tplSuggest");
    expect(!pSug || !shown(pRig, pSug), "h: the auto-suggest button is hidden in the production-lite state");
    pRig->pPage->setProductionMode(false, QString());
    pump(400);
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxpermtpl：没权限与生产精简态——多模板改名 / 启停（h）
// ============================================================================
int scenarioPermTpl(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    pRig->bPermit = false;
    const int nIdx0 = pRig->undoIndex();
    expect(renameByTyping(pRig, QStringLiteral("没权限的新名")), "h: rename typed without permission");
    expect(tplItemsOf(pRig).value(0).strName == QStringLiteral("模板A") && pRig->undoIndex() == nIdx0, "h: rename without permission writes nothing");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("权限")), "h: and the hint says no permission", pRig->pPage->hintShown());
    QLineEdit* pEdit = pRig->pPage->findChild<QLineEdit*>(QStringLiteral("tplTplName"));
    expect(pEdit && pEdit->text() == QStringLiteral("模板A"), "h: and the name box goes back", pEdit ? pEdit->text() : QString());
    expect(clickEnableBox(pRig), "h: enable box clicked without permission");
    expect(tplItemsOf(pRig).value(0).bOn && pRig->undoIndex() == nIdx0, "h: toggling without permission writes nothing");
    QCheckBox* pOn = pRig->pPage->findChild<QCheckBox*>(QStringLiteral("tplTplOn"));
    expect(pOn && pOn->isChecked(), "h: and the box goes back to ticked");
    // ---- 生产精简态：名字框与启用勾不可改 ----
    pRig->bPermit = true;
    pRig->pPage->setProductionMode(true, QString::fromLatin1(kSt));
    pump(400);
    pEdit = pRig->pPage->findChild<QLineEdit*>(QStringLiteral("tplTplName"));
    pOn = pRig->pPage->findChild<QCheckBox*>(QStringLiteral("tplTplOn"));
    expect(!pEdit || !pEdit->isEnabled(), "h: the name box can not be edited in the production-lite state");
    expect(!pOn || !pOn->isEnabled(), "h: the enable box can not be changed in the production-lite state");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxshot：截图自查（不进 doctest；手动 --tplextras-ui-child tpxshot <根目录>，环境变量 QUARTZ_TPX_SHOT = 输出 PNG 路径）
// ============================================================================
int scenarioShot(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("乙")), "blank node selected");
    pRig->pCtl->onRoiDrawn(pRig->roiShape);
    expect(trainByClick(pRig), "node trained");
    expect(pRig->selectEntry(QStringLiteral("乙")), "node reselected");
    expect(openExtras(pRig), "extras expanded");
    pRig->settle();
    Theme::instance().apply(ThemeKind::Light);   // 20261111 ZJH 套上全局样式表
    pRig->pPage->resize(1500, 1000);
    pump(600);
    const QString strOut = QString::fromLocal8Bit(qgetenv("QUARTZ_TPX_SHOT"));   // 20261111 ZJH 输出路径
    if (!strOut.isEmpty()) pRig->pPage->grab().save(strOut);
    return g_nFails == 0 ? 0 : 1;
}

}  // namespace

// 20261111 ZJH 子进程入口（TestMain 见到 --tplextras-ui-child 就调它，不进 doctest）。argv[2] = 场景，argv[3] = 根目录
int runTplExtrasUiChild(int argc, char** argv) {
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
    QCoreApplication::setOrganizationName(QStringLiteral("QuartzTplExtrasUiChildTest"));   // 20261111 ZJH 设置写到别处
    QCoreApplication::setApplicationName(QStringLiteral("QuartzTplExtrasUiChildTest"));
    const QString strScenario = QString::fromLocal8Bit(argv[2]);   // 20261111 ZJH 场景名
    const QString strRoot = QString::fromLocal8Bit(argv[3]);       // 20261111 ZJH 临时根目录
    QSettings::setDefaultFormat(QSettings::IniFormat);             // 20261111 ZJH 设置一律写临时目录（不碰用户注册表）
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, strRoot + QStringLiteral("/settings"));
    quartz::foundation::Paths::setRoot(strRoot);                   // 20261111 ZJH 日志 / 审计 / recipes 落临时根
    quartz::foundation::LoggerConfig logCfg;
    logCfg.strDir = strRoot + QStringLiteral("/logs");
    quartz::foundation::Logger::instance().start(logCfg);
    int nRc = 91;   // 20261111 ZJH 没认得场景
    if (strScenario == QStringLiteral("tpxbundle")) nRc = scenarioBundle(strRoot);
    else if (strScenario == QStringLiteral("tpxshape")) nRc = scenarioShape(strRoot);
    else if (strScenario == QStringLiteral("tpxhealth")) nRc = scenarioHealth(strRoot);
    else if (strScenario == QStringLiteral("tpxlevel")) nRc = scenarioLevel(strRoot);
    else if (strScenario == QStringLiteral("tpxmulti")) nRc = scenarioMulti(strRoot);
    else if (strScenario == QStringLiteral("tpxsuggest")) nRc = scenarioSuggest(strRoot);
    else if (strScenario == QStringLiteral("tpxsteps")) nRc = scenarioSteps(strRoot);
    else if (strScenario == QStringLiteral("tpxperm")) nRc = scenarioPerm(strRoot);
    else if (strScenario == QStringLiteral("tpxpermtpl")) nRc = scenarioPermTpl(strRoot);
    else if (strScenario == QStringLiteral("tpxshot")) nRc = scenarioShot(strRoot);
    else std::printf("FAIL unknown scenario\n");
    quartz::test::uiChildFinish(nRc, argv[2]);   // 20261111 ZJH 打结论行、直接终止本进程
}

namespace {
// 20261111 ZJH 父进程：起子进程跑一个场景
int runTplExtrasUiChildProcess(const QString& strScenario, QString* pOut) {
    return quartz::test::runUiChildProcess(QStringLiteral("--tplextras-ui-child"), strScenario, pOut);   // 20261111 ZJH 子进程退出码或 kUiChild* 负码
}
// 20261111 ZJH 跑一个场景并断言全过
void checkScenario(const char* szScenario) {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runTplExtrasUiChildProcess(QString::fromLatin1(szScenario), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS ") + QString::fromLatin1(szScenario)));   // 20261111 ZJH 结论行
}

// 20261111 ZJH 纯逻辑用的注册表
qv::ToolRegistry& unitRegistry() {
    static qv::ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        qv::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}
}  // namespace

TEST_CASE("S3-1 template bundle in the template page: export on a modelled node and import into a blank node of the same tool (params, files, state, evaluation, one undo step); grey with a reason when it cannot export; cancel / bad folder change nothing") {
    checkScenario("tpxbundle");
}

TEST_CASE("S3-2 standard shape in the template page: circle and cross are generated, trained, usable for matching and undone; cancelling changes nothing") {
    checkScenario("tpxshape");
}

TEST_CASE("S3-3 model box health in the template page: a good box shows the normal verdict, a box on a flat area the warning, and the verdict follows an image change and a box change") {
    checkScenario("tpxhealth");
}

TEST_CASE("S3-4 pyramid level slider in the template page: grey without a model, top = the model's real level count, each level shows exactly that level's contours, reset on entry change") {
    checkScenario("tpxlevel");
}

TEST_CASE("S3-5 multi-template in the template page: rename (duplicate / blank / reserved refused), disable / enable with the list mark, add / remove, each one undo step") {
    checkScenario("tpxmulti");
}

TEST_CASE("S3-6 auto-suggest model box in the template page: box on the part into the draft (undoable), the reason when there is no suggestion") {
    checkScenario("tpxsuggest");
}

TEST_CASE("S3-7 the five modelling steps of the old window each have an entry in the template page: image, model box, search box, mask, train") {
    checkScenario("tpxsteps");
}

TEST_CASE("S3-h template page without permission / in the production-lite state: import and standard shape are refused with a reason, the write entries are hidden") {
    checkScenario("tpxperm");
}

TEST_CASE("S3-h multi-template rename / toggle without permission / in the production-lite state are refused or disabled") {
    checkScenario("tpxpermtpl");
}

// 20261111 ZJH 纯逻辑：多模板的改名 / 启停（TemplateAccess）。真注册表 + 内存方案，不碰界面
TEST_CASE("S3-5 renameTemplateItem / setTemplateEnabled: only the name / the switch changes; duplicate, blank, reserved and stale names are refused") {
    qv::ToolRegistry& reg = unitRegistry();
    qv::Solution sol;
    qv::StationDef st;
    st.strName = QStringLiteral("工位");
    qv::FlowNode n = mk(QStringLiteral("多"), QStringLiteral("ShapeMatch"));
    QVector<TemplateItem> vec;   // 20261111 ZJH 三份：A 启用、B 停用、C 启用
    for (const QString& strName : {QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}) {
        TemplateItem it;
        it.strName = strName;
        it.bOn = strName != QStringLiteral("B");
        it.strRefImage = QStringLiteral("assets/工位/多_%1.ref.png").arg(strName);
        it.roiModel = {{"r1", 1.0}, {"c1", 2.0}, {"r2", 30.0}, {"c2", 40.0}};
        vec << it;
    }
    n.params.set(keyTemplates(), serializeTemplates(vec));
    st.flow.nodes << n;
    sol.stations.push_back(st);
    const auto fnEntry = [&](int nIdx) {   // 20261111 ZJH 现取清单里第 nIdx 份的条目
        const TemplateEntryList lst = templateEntries(sol, reg);
        for (const TemplateEntry& e : lst.vecEntries) {
            if (e.nTemplate == nIdx) return e;
        }
        return TemplateEntry();
    };
    const auto fnItems = [&] { return parseTemplates(sol.station(QStringLiteral("工位"))->flow.node(QStringLiteral("多"))->params.value(keyTemplates()).toString()); };
    QString strErr;
    // ---- 改名：只改名字 ----
    REQUIRE(fnEntry(1).nTemplate == 1);
    CHECK(renameTemplateItem(&sol, reg, fnEntry(1), QStringLiteral("  新B "), &strErr));   // 20261111 ZJH 首尾空白去掉
    QVector<TemplateItem> v1 = fnItems();
    REQUIRE(v1.size() == 3);
    CHECK(v1[1].strName == QStringLiteral("新B"));
    CHECK_FALSE(v1[1].bOn);   // 20261111 ZJH 停用状态不动
    CHECK(v1[1].strRefImage == vec[1].strRefImage);
    CHECK(v1[1].roiModel == vec[1].roiModel);
    CHECK(v1[0].strName == QStringLiteral("A"));
    CHECK(v1[2].strName == QStringLiteral("C"));
    // ---- 重名 / 空名 / 保留词 / 同名（没变）----
    strErr.clear();
    CHECK_FALSE(renameTemplateItem(&sol, reg, fnEntry(0), QStringLiteral("C"), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(fnItems()[0].strName == QStringLiteral("A"));
    strErr.clear();
    CHECK_FALSE(renameTemplateItem(&sol, reg, fnEntry(0), QStringLiteral("   "), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    strErr.clear();
    CHECK_FALSE(renameTemplateItem(&sol, reg, fnEntry(0), QStringLiteral("all"), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(renameTemplateItem(&sol, reg, fnEntry(0), QStringLiteral("best"), &strErr));
    // ---- 过期条目（名字已不是它）/ 单份条目 / 节点没了 ----
    TemplateEntry eStale = fnEntry(1);
    eStale.strTemplate = QStringLiteral("B");   // 20261111 ZJH 条目还记着改名前的名字
    strErr.clear();
    CHECK_FALSE(renameTemplateItem(&sol, reg, eStale, QStringLiteral("X"), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    TemplateEntry eSingle = fnEntry(0);
    eSingle.nTemplate = -1;
    CHECK_FALSE(renameTemplateItem(&sol, reg, eSingle, QStringLiteral("X"), &strErr));
    CHECK_FALSE(setTemplateEnabled(&sol, reg, eSingle, false, &strErr));
    TemplateEntry eGone = fnEntry(0);
    eGone.strNode = QStringLiteral("没有这个节点");
    CHECK_FALSE(renameTemplateItem(&sol, reg, eGone, QStringLiteral("X"), &strErr));
    // ---- 启停：只改开关 ----
    CHECK(setTemplateEnabled(&sol, reg, fnEntry(0), false, &strErr));
    QVector<TemplateItem> v2 = fnItems();
    CHECK_FALSE(v2[0].bOn);
    CHECK(v2[0].strName == QStringLiteral("A"));
    CHECK(v2[0].strRefImage == vec[0].strRefImage);
    CHECK(v2[1].strName == QStringLiteral("新B"));
    CHECK(v2[2].bOn);
    CHECK(fnEntry(0).bTemplateOn == false);   // 20261111 ZJH 清单条目带上启用状态（左栏标「停用」、右栏的启用勾读它）
    CHECK(fnEntry(1).bTemplateOn == false);   // 20261111 ZJH B 一开始就是停用的
    CHECK(fnEntry(2).bTemplateOn == true);
    CHECK(setTemplateEnabled(&sol, reg, fnEntry(1), true, &strErr));
    CHECK(fnItems()[1].bOn);
    CHECK(fnEntry(1).bTemplateOn == true);
    CHECK(setTemplateEnabled(&sol, reg, fnEntry(1), true, &strErr));   // 20261111 ZJH 已经是启用：再开一次也不报错
    CHECK(fnItems()[1].bOn);
}
