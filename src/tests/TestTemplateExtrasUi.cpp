// 20261111 ZJH S3（节点设置窗口整窗退役，第三段）：模板页补齐——存 / 装模板包、标准形状、模型区体检、金字塔层滑块、多模板改名与启停、自动建议模型区、
// 建模五步主线逐项对照——这几样原来只有「节点设置」窗口里的建模页（ModelPage + 模板浏览窗）才有，搬进主界面的模板页后的界面用例。
// 同 TestCavityTemplateUi 的做法：本测试进程只有 QCoreApplication，界面在子进程里跑（自己这个 exe 带 --tplextras-ui-child <场景> <根目录>，
// TestMain 拦下、不进 doctest）；子进程 offscreen、设置与日志一律写临时根目录、工程师登录、uiChildFinish 直接终止本进程收尾；父进程只看退出码与输出。
// 用例都走用户路径：点模板页右栏上的按钮、拖金字塔层滑块、在名字框里敲回车、勾启用框；文件框与取参数的小对话框用注入钩子代替（不真弹框）。
// 图用真 HALCON 的形状匹配（renderStandardShape 合成的标准形状当夹具）真训练、真评估：训练、评估都走模板页接的真评估器（LocalTemplateEvaluator）。
//
// 场景（按任务书的项目编号）：
//   tpxbundle   1 存 / 装模板包：存出的产物齐全；装包 = 包内容进草稿 + 换成包里的参考图 + 自动训练（新名字落盘、不覆盖任何既有文件、v1）、评估找得到件、撤销回得去；不能存时按钮灰且说具体原因；取消 / 坏目录不动
//   tpxbundlerev   装包目标已有固定名参考图 + 版本：原文件字节不变、撤回 v1 读到原图；同一节点装两次 = 两版两套文件
//   tpxbundledraft 装包时已有草稿（框 + 掩模）、眼前没有图：草稿被包整个换掉、图换成包里的、撤销换回旧草稿
//   tpxbundlefail  坏包（类型 / 版本 / 图读不出）、存不下、存时草稿有改动、文件框开着时防抖到点、包里多出的参数留在右栏
//   tpxbundleasset / tpxbundlescoped  装包落盘目录：配方资产目录 / 方案级工位的共享 assets
//   S3c（review_s3b）：tpxrenamekeys 文件键碰撞改名 / tpxhistorychain 改名新增训练后连撤重做 / tpxdeletehistory 删除有历史的模板 / tpxaddskip 新增取名跳过遗留清单 /
//     tpxmultiorigin 多模板装零偏移包撤原点 / tpxbundlerepack 重复存包不留旧掩模 / tpxbundlestale 装包草稿与包图脱钩 / tpxbundlelevel 看层中装包 /
//     tpxbundlenested 文件框开着清单变了 / tpxbundlemisc 来源切训练图、警告清除、没图文案 / tpxmultidropped 多模板丢弃的节点级参数
//   S3d（review_s3c）：tpxdeletefresh 删没训练过的份的撤销 / 重做 / tpxrenamefail 改名迁移失败回滚 / tpxdeleteredofail 重做删除收不走 / tpxdeleteowner 删除不收别人的清单 /
//     tpxownerunknown 属主不明的清单 / tpxstdshapeundo 标准形状撤销后新拖框 / tpxstaleretrain 带标记草稿不排防抖 / tpxstdshapefresh 标准形状起新草稿 /
//     tpxnamehide 页面藏起时名字框不改名 / tpxcrossnode 跨节点文件键碰撞下撤销改名被拒
//   20261112 ZJH 用户走查三项：tpxgenundo（B 标准形状 / 装模板包训练生效后一次撤销整步回去）/ tpxuntrainedon（C 没训练过的份不能产线启用）/ tpxfollowmulti（E 图上有两件时红框不跟着第一个结果走）
//   tpxbundlesplit / tpxmultisplit  钩子的 recipes 目录与全局不同：存包按钩子目录找图；「路径填着而文件不在」的说法（算子按全局路径解析，这种夹具不训练）
//   tpxbundlectx   工作台工位与这一条对不上：标准形状 / 装包 / 点训练都不换图、不留草稿、不训
//   tpxmultibundle 多模板的存 / 装（某一份 ↔ 单份）；停用的模板训练 / 撤回后仍停用
//   tpxrename      多模板改名：版本库、草稿跟着迁，一步撤销 / 重做；名字框不被右栏重建误提交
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
#include "ModelBox.h"            // 转过的模型框（体检的期望值由它折算）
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
#include "TemplateEntries.h"     // 条目清单（改名后的文件键）
#include "TemplateVersions.h"    // 版本库（改名迁移）
#include "TemplateList.h"        // 多模板清单的读写与校验
#include "TemplatePage.h"        // 被测：模板页
#include "TemplatePageController.h"   // 被测：模板页控制器
#include "Theme.h"               // 截图要套上全局样式表
#include "ToolRegistry.h"        // 注册表
#include "UndoSession.h"         // 方案会话的撤销栈

#include <QApplication>
#include <QCheckBox>
#include <QCryptographicHash>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>   // 20261112 ZJH 走查 D：读版本清单里的时期标记
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QScrollArea>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QWheelEvent>
#include <QTest>   // 20261112 ZJH S3e：真键盘 / 真鼠标（QTest::keyClicks / mouseClick 走窗口系统，焦点策略照常给）
#include <QTemporaryDir>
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
    int nRevertDone = 0;                           // 20261111 ZJH S3 修：revertFinished 收到几次
    QVariantMap roiCircle;                         // 20261111 ZJH S3 修：丙那张圆的模型框
    std::function<void()> fnInPick;                // 20261111 ZJH S3 修：文件框开着时发生的事（造「框开着期间防抖到点」）
    HalconCpp::HImage hoCircle;                    // 20261111 ZJH S3 修：丙的参考图（圆，居中）

    // 20261111 ZJH 搭环境
    // 20261111 ZJH S3 修：nAssetMode 0 = 缺省（资产前缀 assets）；1 = 配方声明了自己的资产目录（assets/φ8，训练落 assets/φ8/<工位>/）；
    // 2 = 再加上方案级工位（装配标定点那种：资产写共享 assets/<工位>/，不跟配方的资产目录走）
    // 20261111 ZJH S3 修：bSplitRecipes 真 = 钩子里的 recipes 目录与全局 Paths::recipes() 不是同一个（<根>/recipes_ctl）。
    // 算子（ShapeMatchTool 等）把相对路径一律按全局 Paths::recipes() 解析（abi::resolveRecipePath），所以这种夹具里**不能训练 / 评估**（评估器找不到文件）——
    // 只用来验「不训练的路径是不是都按控制器钩子的目录走」（存模板包）；要训练的场景缺省与全局同一个目录
    bool setUp(const QString& strRootDir, Layout layout, int nAssetMode = 0, bool bSplitRecipes = false) {
        strRoot = strRootDir;                                        // 20261111 ZJH 记下根目录
        strRecipes = bSplitRecipes ? strRoot + QStringLiteral("/recipes_ctl") : quartz::foundation::Paths::recipes();   // 20261111 ZJH recipes 目录（见上：split 才与全局不同）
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
        if (layout == Layout::Bundle) {   // 20261111 ZJH 甲：已有参考图与模型框；乙：空白；丙：已有参考图（圆）与模型框
            fnShape(QStringLiteral("甲"));
            fnShape(QStringLiteral("乙"));
            fnShape(QStringLiteral("丙"));
            qv::FlowNode* pJia = st.flow.node(QStringLiteral("甲"));
            pJia->params.set(QStringLiteral("refImage"), fnRefFile(QStringLiteral("甲")));
            pJia->params.set(QStringLiteral("modelRoi"), roiShape);
            if (!shapeScene(QStringLiteral("circle"), 100.0, 480, 360, &hoCircle, &roiCircle)) return false;   // 20261111 ZJH 丙的参考图：圆
            const QString strRelBing = QStringLiteral("assets/%1/丙.ref.png").arg(QString::fromLatin1(kSt));
            hoCircle.WriteImage("png", 0, (strRecipes + QLatin1Char('/') + strRelBing).toStdString().c_str());
            qv::FlowNode* pBing = st.flow.node(QStringLiteral("丙"));
            pBing->params.set(QStringLiteral("refImage"), strRelBing);
            pBing->params.set(QStringLiteral("modelRoi"), roiCircle);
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
            fnShape(QStringLiteral("单"));   // 20261111 ZJH S3 修：再挂一个空白的单份形状匹配（多模板的包装进它 / 它的包装进多模板某一份的往返用）
        }
        if (nAssetMode >= 1) sol.extra.insert(QStringLiteral("assetDir"), QStringLiteral("assets/φ8"));   // 20261111 ZJH S3 修：配方自己的资产目录
        if (nAssetMode >= 2) st.extra.insert(QStringLiteral("solutionScoped"), true);                      // 20261111 ZJH S3 修：方案级工位：资产要落共享 assets，不是 assets/φ8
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
            if (fnInPick) fnInPick();   // 20261111 ZJH S3 修：框开着期间发生的事（模态框里事件循环照转：防抖计时器会到点）
            return strPickDir;
        };
        h.fnMakeEvaluator = [this] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<LocalTemplateEvaluator>(registry)); };   // 20261111 ZJH 真评估器
        pCtl = new TemplatePageController(sol, registry, h);   // 20261111 ZJH 故意不释放
        pUndo = std::make_unique<UndoSession>(sol);            // 20261111 ZJH 方案会话
        pCtl->setUndoSession(pUndo.get(), [] { return true; });
        QObject::connect(pCtl, &TemplatePageController::trainFinished, pCtl, [this](bool) { ++nTrainDone; });   // 20261111 ZJH 数训练结束
        QObject::connect(pCtl, &TemplatePageController::revertFinished, pCtl, [this](bool) { ++nRevertDone; });   // 20261111 ZJH S3 修：数撤回结束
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

// 20261112 ZJH 走查 A：大图此刻画的显示包里全部折线的外接框（x = 列、y = 行）；没有折线时 *pbValid 为假
void drawnPolylineBox(TpxRig* pRig, bool* pbValid, double* pdMinX, double* pdMaxX, double* pdMinY, double* pdMaxY) {
    *pbValid = false;
    const auto pPack = pRig->pPage->strip()->view()->displayPack();   // 20261112 ZJH 此刻画的显示包
    if (!pPack) return;
    for (const quartz::abi::OverlayItem& it : pPack->overlays) {
        if (it.kind != quartz::abi::OverlayKind::Polyline) continue;   // 20261112 ZJH 只看折线
        for (const QPointF& p : it.pts) {
            if (!*pbValid) { *pbValid = true; *pdMinX = *pdMaxX = p.x(); *pdMinY = *pdMaxY = p.y(); continue; }
            *pdMinX = std::min(*pdMinX, p.x()); *pdMaxX = std::max(*pdMaxX, p.x());
            *pdMinY = std::min(*pdMinY, p.y()); *pdMaxY = std::max(*pdMaxY, p.y());
        }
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


// 20261111 ZJH S3 修：recipes 目录下全部「资产文件」（png / hobj）的字节指纹——装包 / 撤销前后核「任何既有资产不被覆盖」。版本清单、模型摘要这类会随训练正常变化的不进
QMap<QString, QByteArray> snapshotAssets(const QString& strDir) {
    QMap<QString, QByteArray> map;   // 20261111 ZJH 路径 → MD5
    QDirIterator it(strDir, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString strPath = it.next();
        if (!strPath.endsWith(QStringLiteral(".png")) && !strPath.endsWith(QStringLiteral(".hobj"))) continue;   // 20261111 ZJH 只看资产
        QFile f(strPath);
        if (f.open(QIODevice::ReadOnly)) map.insert(strPath, QCryptographicHash::hash(f.readAll(), QCryptographicHash::Md5));
    }
    return map;
}

// 20261111 ZJH S3 修：before 里的每一个文件现在都还在、字节一样；不一样的路径写进 *pWhy
bool assetsUnchanged(const QMap<QString, QByteArray>& before, const QString& strDir, QString* pWhy) {
    const QMap<QString, QByteArray> now = snapshotAssets(strDir);
    for (auto it = before.cbegin(); it != before.cend(); ++it) {
        if (!now.contains(it.key()) || now.value(it.key()) != it.value()) {
            if (pWhy) *pWhy = it.key();
            return false;
        }
    }
    return true;
}

// 20261111 ZJH S3 修：一个文件的 MD5（读不到空）
QByteArray md5Of(const QString& strPath) {
    QFile f(strPath);
    return f.open(QIODevice::ReadOnly) ? QCryptographicHash::hash(f.readAll(), QCryptographicHash::Md5) : QByteArray();
}

// 20261111 ZJH S3 修：点「装模板包…」（用户路径）：把「选文件夹」钩子交回 strDir、点按钮；交回点了没有
bool importVia(TpxRig* pRig, const QString& strDir) {
    if (!openExtras(pRig)) return false;
    pRig->strPickDir = strDir;
    return clickName(pRig, "tplBundleImport");
}

// 20261111 ZJH S3 修：选中 strNode（多模板带模板名）→ 展开「更多」→ 点「存模板包…」存到 strDir；交回目录里 template.json 在不在
bool exportVia(TpxRig* pRig, const QString& strNode, const QString& strTemplate, const QString& strDir) {
    if (!pRig->selectEntry(strNode, strTemplate) || !openExtras(pRig)) return false;
    pRig->strPickDir = strDir;
    if (!clickName(pRig, "tplBundleExport")) return false;
    pump(200);
    return QFile::exists(strDir + QStringLiteral("/template.json"));
}

// 20261111 ZJH S3 修：等训练在 nBefore 之后又结束了一次并稳下来；交回结束了没有
bool waitTrained(TpxRig* pRig, int nBefore) {
    const bool bDone = waitFor([&] { return pRig->nTrainDone > nBefore; }, 90000);
    pRig->settle();
    return bDone;
}

// 20261111 ZJH S3 修：把 strSrc 这个包复制到 strDst，再让 fnEdit 改它的 template.json（造「版本不对 / 类型不对 / 多一个不认的参数」的包）
bool craftBundle(const QString& strSrc, const QString& strDst, const std::function<void(QJsonObject*)>& fnEdit) {
    QDir().mkpath(strDst);
    for (const QString& strName : QDir(strSrc).entryList(QDir::Files)) {
        QFile::remove(strDst + QLatin1Char('/') + strName);
        if (!QFile::copy(strSrc + QLatin1Char('/') + strName, strDst + QLatin1Char('/') + strName)) return false;
    }
    QFile f(strDst + QStringLiteral("/template.json"));
    if (!f.open(QIODevice::ReadOnly)) return false;
    QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    fnEdit(&o);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(QJsonDocument(o).toJson());
    return true;
}

// 20261111 ZJH S3 修：人在图上拖出一个框（视图的 roiDrawn 就是鼠标松手发的那条）
void dragRoi(TpxRig* pRig, const QVariantMap& roi) {
    emit pRig->pPage->strip()->view()->roiDrawn(roi);
    pump(200);
}

// 20261111 ZJH S3 修：一个文件目录下版本清单文件（含收起的 .orphan）个数
int manifestFiles(const QString& strRecipes, const QString& strFilter) {
    return static_cast<int>(QDir(strRecipes + QStringLiteral("/assets/") + QString::fromLatin1(kSt) + QStringLiteral("/versions")).entryList(QStringList{strFilter}, QDir::Files).size());
}

// 20261111 ZJH S3 修：选中条目的最大版本号（版本表为空 = 0）
int topVersion(TpxRig* pRig) {
    int nTop = 0;   // 20261111 ZJH 最大版本号
    for (const TplVersionRow& row : pRig->pCtl->versionRows()) nTop = std::max(nTop, row.nVersion);   // 20261111 ZJH 逐行取最大
    return nTop;
}

// 20261111 ZJH S3 修：右栏「装包警告」那一行此刻的字（没露 = 空串）
QString importWarnText(TpxRig* pRig) {
    QLabel* pLab = labelOf(pRig, "tplImportWarn");   // 20261111 ZJH 警告标签
    return (pLab && shown(pRig, pLab)) ? pLab->text() : QString();
}

// 20261111 ZJH S3 修：recipes 下相对路径 → 绝对路径（夹具的 recipes 目录与全局路径不同，别走 resolveRecipePath）
QString absRef(TpxRig* pRig, const QString& strRel) { return QDir(pRig->strRecipes).filePath(strRel); }

// 20261111 ZJH S3 修：把模型框往里收 nPx 像素（造一个与线上不同的草稿框）
QVariantMap shrunkRoi(const QVariantMap& roi, double dPx) {
    QVariantMap out = roi;   // 20261111 ZJH 拷一份
    out[QStringLiteral("r1")] = roi.value(QStringLiteral("r1")).toDouble() + dPx;
    out[QStringLiteral("c1")] = roi.value(QStringLiteral("c1")).toDouble() + dPx;
    out[QStringLiteral("r2")] = roi.value(QStringLiteral("r2")).toDouble() - dPx;
    out[QStringLiteral("c2")] = roi.value(QStringLiteral("c2")).toDouble() - dPx;
    return out;
}

// ============================================================================
// 场景 tpxbundle：存 / 装模板包（项目 1）——S3 修后的口径：装包 = 包内容进草稿 + 换成包里的参考图 + 自动训练（新名字落盘，不覆盖任何现有文件）
// ============================================================================
int scenarioBundle(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();   // 20261111 ZJH 故意不释放
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strBundle = strRoot + QStringLiteral("/bundle_out");   // 20261111 ZJH 模板包目录
    // ---- 乙：还没建过模，存模板包的按钮灰、说原因（原因要是具体的那句，不只是「非空」）----
    expect(pRig->selectEntry(QStringLiteral("乙")), "blank node selected");
    expect(openExtras(pRig), "extras section expanded");
    QPushButton* pExp = btnOf(pRig, "tplBundleExport");
    QString strWhyNot;   // 20261111 ZJH 纯逻辑层给的原因
    canExportTemplate(pRig->sol, pRig->registry, QString::fromLatin1(kSt), QStringLiteral("乙"), &strWhyNot, pRig->strRecipes);
    expect(strWhyNot.contains(QStringLiteral("还没建过模")), "1: the pure check names the concrete reason", strWhyNot);
    expect(pExp && !pExp->isEnabled(), "1: export is grey on a node that was never modelled");
    expect(pExp && pExp->toolTip().contains(QStringLiteral("还没建过模")), "1: the grey export button says why (tooltip)", pExp ? pExp->toolTip() : QString());
    QLabel* pWhy = labelOf(pRig, "tplExtrasWhy");   // 20261111 ZJH 原因行
    expect(pWhy && shown(pRig, pWhy) && pWhy->text().contains(QStringLiteral("还没建过模")), "1: the reason line under the buttons says why", pWhy ? pWhy->text() : QString("<no label>"));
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
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty() && pRig->undoIndex() == nIdx0 && !pRig->pCtl->draft().dirty(), "1: a cancelled file box changes nothing");
    QDir().mkpath(strRoot + QStringLiteral("/not_a_bundle"));
    pRig->strPickDir = strRoot + QStringLiteral("/not_a_bundle");   // 20261111 ZJH 一个空目录
    expect(clickName(pRig, "tplBundleImport"), "1: import clicked (a folder that is no bundle)");
    pump(300);
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty() && pRig->undoIndex() == nIdx0 && !pRig->pCtl->draft().dirty(), "1: a folder that is no bundle changes nothing");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("template.json")), "1: and the hint says what is wrong", pRig->pPage->hintShown());
    // ---- 装进空白同类节点（R1）：包内容进草稿、图换成包里的参考图、自动训练；新名字落盘、不覆盖任何既有文件、版本 v1 ----
    const QMap<QString, QByteArray> mapAssets0 = snapshotAssets(pRig->strRecipes);   // 20261111 ZJH 装入前全部资产的字节指纹
    const int nDone0 = pRig->nTrainDone;   // 20261111 ZJH 装入前训练结束了几次
    pRig->strPickDir = strBundle;
    expect(clickName(pRig, "tplBundleImport"), "1: import clicked");
    // 20261111 ZJH 装完的这一刻（训练刚开）：眼前的图就是包里的参考图（评审 I2：装完换图），说得出来历
    expect(pRig->pCtl->imageSource() == TplImageSource::Generated && pRig->pCtl->imageLabel().contains(QStringLiteral("模板包参考图")), "1: the picture became the bundle's reference image",
           pRig->pCtl->imageLabel());
    expect(pRig->pCtl->image().IsInitialized() && pRig->pCtl->image().Width().L() == 480, "1: and it is that image (480 px wide)");
    expect(waitTrained(pRig, nDone0), "1: the import trained the template through the page's own chain");
    const QString strRef = pRig->param(QStringLiteral("乙"), QStringLiteral("refImage"));   // 20261111 ZJH 训练后的参考图（相对 recipes）
    expect(strRef.contains(QStringLiteral(".v1-")) && QFile::exists(absRef(pRig, strRef)), "1: the reference image landed under a versioned new name", strRef);
    expect(!QFile::exists(absRef(pRig, QStringLiteral("assets/%1/乙.ref.png").arg(QString::fromLatin1(kSt)))), "1: no fixed-name <node>.ref.png was written (evaluation B1)");
    expect(pRig->paramMap(QStringLiteral("乙"), QStringLiteral("modelRoi")) == pRig->roiShape, "1: the model box landed");
    const QString strKeyYi = pRig->pCtl->current() ? pRig->pCtl->current()->key() : QString();
    expect(pRig->pCtl->pillOf(strKeyYi) == QStringLiteral("v1"), "1: the entry shows version v1", pRig->pCtl->pillOf(strKeyYi));
    expect(pRig->pCtl->versionRows().size() == 1 && pRig->pCtl->versionRows().first().strNote.contains(QStringLiteral("模板包参考图")), "1: the version note says where the training image came from",
           pRig->pCtl->versionRows().isEmpty() ? QString() : pRig->pCtl->versionRows().first().strNote);
    expect(pRig->pCtl->lastBacktest().value(QStringLiteral("pass")).toBool(), "1: the backtest passed");
    expect(!pRig->pCtl->draft().dirty(), "1: the draft was consumed by the training");
    QString strChanged;   // 20261111 ZJH 被改过的既有资产
    expect(assetsUnchanged(mapAssets0, pRig->strRecipes, &strChanged), "1: no existing asset file was overwritten by the import (B1)", strChanged);
    // 20261111 ZJH 装进去的模板在调机图（十字）上找得到件：评估用线上那份、图是调机图
    pRig->pCtl->setImageSource(TplImageSource::Current);
    expect(waitFound(pRig), "1: the evaluation on the setup image finds the part with the imported template");
    // 20261112 ZJH 修 B（用户走查「撤销一次要整步回去」）：装包 = 草稿 + 框 + 训练，在撤销栈里是一整步
    expect(pRig->undoIndex() == nIdx0 + 1, "1: the import (draft + box + training) is one undo step", QStringLiteral("%1 -> %2").arg(nIdx0).arg(pRig->undoIndex()));
    // ---- 撤销回装入前：参数、草稿都回去，任何既有文件的字节都不变（撤销不删新写的版本文件）----
    int nUndone = 0;   // 20261111 ZJH 撤了几步
    QString strUndoWhy;
    while (pRig->undoIndex() > nIdx0 && nUndone < 4) {
        if (!pRig->pUndo->undo(&strUndoWhy)) break;
        ++nUndone;
        pRig->settle();
    }
    expect(nUndone == 1, "1: one undo step takes the whole import back", QStringLiteral("%1 %2").arg(nUndone).arg(strUndoWhy));
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty(), "1: undo puts the reference image param back", pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")));
    expect(pRig->paramMap(QStringLiteral("乙"), QStringLiteral("modelRoi")) != pRig->roiShape, "1: and the model box back");
    expect(!pRig->pCtl->draft().dirty(), "1: and leaves no draft behind (there was none before)");
    expect(assetsUnchanged(mapAssets0, pRig->strRecipes, &strChanged), "1: undo does not touch any pre-existing asset either", strChanged);
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxbundlerev：目标已有固定名参考图 + 版本时装包 → 撤回 v1 读的还是原来那张图；同一节点装两次 → 两版两套文件（B1 / 缺口 1、2）
// ============================================================================
int scenarioBundleRev(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strBundleC = strRoot + QStringLiteral("/bundle_c");   // 20261111 ZJH 丙（圆）存的包
    const QString strBundleJ = strRoot + QStringLiteral("/bundle_j");   // 20261111 ZJH 甲（十字）存的包
    expect(exportVia(pRig, QStringLiteral("丙"), QString(), strBundleC), "bundle of the circle node made");
    expect(exportVia(pRig, QStringLiteral("甲"), QString(), strBundleJ), "bundle of the cross node made");
    // ---- 甲自己已有 <节点>.ref.png：装进圆的包后原文件字节不变；撤回 v1 读到原来那张图（旧做法原地覆盖它，撤回时指纹对不上被拒）----
    const QString strJiaRef = pRig->param(QStringLiteral("甲"), QStringLiteral("refImage"));   // 20261111 ZJH 甲原来的参考图（相对 recipes）
    const QByteArray md5Jia0 = md5Of(absRef(pRig, strJiaRef));                                   // 20261111 ZJH 它装入前的指纹
    expect(!md5Jia0.isEmpty(), "fixture: 甲 has its own reference image file", strJiaRef);
    expect(pRig->selectEntry(QStringLiteral("甲")), "node 甲 selected");
    int nDone = pRig->nTrainDone;
    expect(importVia(pRig, strBundleC), "import clicked on 甲 (circle bundle)");
    expect(waitTrained(pRig, nDone), "trained after the import");
    const QString strJiaRef2 = pRig->param(QStringLiteral("甲"), QStringLiteral("refImage"));
    expect(strJiaRef2 != strJiaRef && strJiaRef2.contains(QStringLiteral(".v")), "the new reference image has a new versioned name", strJiaRef2);
    expect(md5Of(absRef(pRig, strJiaRef)) == md5Jia0, "B1: the target's own reference image is byte-identical after the import");
    expect(topVersion(pRig) >= 2, "甲 now has the original (v1) and the imported version", QString::number(topVersion(pRig)));
    const int nRev0 = pRig->nRevertDone;
    expect(pRig->pCtl->revertTo(1), "revert to v1 accepted (its files verify against their fingerprints)");
    expect(waitFor([&] { return pRig->nRevertDone > nRev0; }, 60000), "revert finished");
    pRig->settle();
    expect(pRig->param(QStringLiteral("甲"), QStringLiteral("refImage")) == strJiaRef, "revert to v1 brings the original reference image path back", pRig->param(QStringLiteral("甲"), QStringLiteral("refImage")));
    expect(md5Of(absRef(pRig, strJiaRef)) == md5Jia0, "and that file still reads the original image");
    // ---- 乙：先后装两个包 → 两版、两套文件，前一版的文件字节不变 ----
    expect(pRig->selectEntry(QStringLiteral("乙")), "node 乙 selected");
    const QMap<QString, QByteArray> mapAssets0 = snapshotAssets(pRig->strRecipes);
    const int nIdx0 = pRig->undoIndex();
    nDone = pRig->nTrainDone;
    expect(importVia(pRig, strBundleC), "first import clicked");
    expect(waitTrained(pRig, nDone), "first import trained");
    const QString strRef1 = pRig->param(QStringLiteral("乙"), QStringLiteral("refImage"));
    const QMap<QString, QByteArray> mapAssets1 = snapshotAssets(pRig->strRecipes);
    nDone = pRig->nTrainDone;
    expect(importVia(pRig, strBundleJ), "second import clicked");
    expect(waitTrained(pRig, nDone), "second import trained");
    const QString strRef2 = pRig->param(QStringLiteral("乙"), QStringLiteral("refImage"));
    expect(!strRef1.isEmpty() && strRef1 != strRef2 && QFile::exists(absRef(pRig, strRef1)) && QFile::exists(absRef(pRig, strRef2)), "two imports leave two reference images", strRef1 + QStringLiteral(" | ") + strRef2);
    QString strChanged;
    expect(assetsUnchanged(mapAssets1, pRig->strRecipes, &strChanged), "the second import did not overwrite the first one's files", strChanged);
    expect(topVersion(pRig) == 2 && pRig->pCtl->versionRows().size() == 2, "two imports = two versions", QString::number(pRig->pCtl->versionRows().size()));
    expect(pRig->paramMap(QStringLiteral("乙"), QStringLiteral("modelRoi")) == pRig->roiShape, "the second bundle's model box is the live one");
    expect(pRig->undoIndex() - nIdx0 == 2, "two imports = one undo step each (draft + box + training)", QString::number(pRig->undoIndex() - nIdx0));   // 20261112 ZJH 修 B：装包 + 训练是一整步
    int nUndone = 0;
    QString strUndoWhy;
    while (pRig->undoIndex() > nIdx0 && nUndone < 8) {
        if (!pRig->pUndo->undo(&strUndoWhy)) break;
        ++nUndone;
        pRig->settle();
    }
    expect(nUndone == 2 && pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty(), "undoing everything empties 乙 again", QStringLiteral("%1 %2").arg(nUndone).arg(strUndoWhy));
    expect(assetsUnchanged(mapAssets1, pRig->strRecipes, &strChanged), "and still no existing file changed", strChanged);
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxbundledraft：装包时这一条已有草稿（框 + 掩模）、眼前没有图——草稿被包的内容整个换掉（评审 I1），图换成包里的（I2），撤销换回旧草稿
// ============================================================================
int scenarioBundleDraft(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strBundle = strRoot + QStringLiteral("/bundle_j");
    expect(exportVia(pRig, QStringLiteral("甲"), QString(), strBundle), "bundle made");
    pRig->hoPinned = HalconCpp::HImage();   // 20261111 ZJH 工位没有调机图：装完图要换成包里的参考图
    expect(pRig->selectEntry(QStringLiteral("乙")), "node 乙 selected");
    expect(!pRig->pCtl->image().IsInitialized(), "fixture: no picture before the import");
    // 20261111 ZJH 草稿：用户拖了一个框、还涂了一块掩模
    const QVariantMap roiUser{{"r1", 20.0}, {"c1", 30.0}, {"r2", 90.0}, {"c2", 100.0}};
    dragRoi(pRig, roiUser);
    HalconCpp::HRegion hoUserMask;
    hoUserMask.GenRectangle1(30.0, 40.0, 60.0, 70.0);
    pRig->pCtl->setMaskLayers(hoUserMask, [] { HalconCpp::HRegion h; h.GenEmptyRegion(); return h; }(), QStringLiteral("test mask"));
    pRig->settle();
    expect(pRig->pCtl->draft().bRoi && pRig->pCtl->draft().roi == roiUser && pRig->pCtl->draft().bMask, "fixture: the draft has the user's box and mask");
    const int nIdx0 = pRig->undoIndex();
    const int nDone0 = pRig->nTrainDone;
    expect(importVia(pRig, strBundle), "import clicked with a draft present");
    expect(pRig->pCtl->image().IsInitialized() && pRig->pCtl->imageLabel().contains(QStringLiteral("模板包参考图")), "I2: the picture is the bundle's reference image (there was none)",
           pRig->pCtl->imageLabel());
    expect(waitTrained(pRig, nDone0), "trained");
    expect(pRig->paramMap(QStringLiteral("乙"), QStringLiteral("modelRoi")) == pRig->roiShape, "I1: the trained box is the bundle's, not the user's old draft box");
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("maskFile")).isEmpty(), "I1: the user's old mask did not leak into the model");
    expect(!pRig->pCtl->draft().dirty(), "I1: no stale draft is left");
    // 20261112 ZJH 修 B：装包 + 训练是一整步；撤一步旧草稿（框 + 掩模）回来
    int nUndone = 0;
    QString strWhy;
    while (pRig->undoIndex() > nIdx0 && nUndone < 4) {
        if (!pRig->pUndo->undo(&strWhy)) break;
        ++nUndone;
        pRig->settle();
    }
    expect(nUndone == 1, "one undo step (import + training are one step)", QStringLiteral("%1 %2").arg(nUndone).arg(strWhy));
    expect(pRig->pCtl->draft().bRoi && pRig->pCtl->draft().roi == roiUser && pRig->pCtl->draft().bMask, "undo brings the user's old draft (box and mask) back");
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty(), "and the params are as before the import");
    // 20261112 ZJH P1b I5：重做一步——回到装包 + 训练之后：参考图回来、草稿清掉（不是放回装包之前的旧草稿）
    expect(pRig->pUndo->redo(&strWhy), "redo works", strWhy);
    pRig->settle();
    expect(!pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty(), "redo brings the imported model back");
    expect(!pRig->pCtl->draft().dirty(), "and the draft is clean after the redo (the user's old draft stays in the undone state)");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxbundlefail：坏包（类型 / 版本 / 参考图读不出）、存不下、存时草稿有改动、文件框开着时防抖到点（I3）、包里多出的参数留在右栏（S6）
// ============================================================================
int scenarioBundleFail(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strGood = strRoot + QStringLiteral("/bundle_j");
    expect(exportVia(pRig, QStringLiteral("甲"), QString(), strGood), "bundle made");
    // ---- 三种坏包：类型对不上 / 版本不认 / 参考图读不出——什么都不动，提示行点出原因 ----
    expect(pRig->selectEntry(QStringLiteral("乙")), "node 乙 selected");
    const int nIdx0 = pRig->undoIndex();
    const QMap<QString, QByteArray> mapAssets0 = snapshotAssets(pRig->strRecipes);
    const auto fnNothingChanged = [&](const char* szWhat) {   // 20261111 ZJH 方案 / 草稿 / 撤销栈 / 图来源 / 文件都没动
        expect(pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty() && pRig->undoIndex() == nIdx0 && !pRig->pCtl->draft().dirty()
                   && pRig->pCtl->imageSource() != TplImageSource::Generated && assetsUnchanged(mapAssets0, pRig->strRecipes, nullptr),
               szWhat);
    };
    expect(craftBundle(strGood, strRoot + QStringLiteral("/bad_type"), [](QJsonObject* o) { o->insert(QStringLiteral("toolType"), QStringLiteral("NccMatch")); }), "fixture: wrong-type bundle");
    expect(importVia(pRig, strRoot + QStringLiteral("/bad_type")), "import clicked (wrong tool type)");
    pump(300);
    expect(pRig->pPage->hintShown().contains(QStringLiteral("NccMatch")) && pRig->pPage->hintShown().contains(QStringLiteral("ShapeMatch")), "13: wrong tool type: the hint names both tools", pRig->pPage->hintShown());
    fnNothingChanged("13: wrong tool type changes nothing");
    expect(craftBundle(strGood, strRoot + QStringLiteral("/bad_ver"), [](QJsonObject* o) { o->insert(QStringLiteral("version"), 99); }), "fixture: wrong-version bundle");
    expect(importVia(pRig, strRoot + QStringLiteral("/bad_ver")), "import clicked (wrong version)");
    pump(300);
    expect(pRig->pPage->hintShown().contains(QStringLiteral("99")), "13: wrong version: the hint names the version", pRig->pPage->hintShown());
    fnNothingChanged("13: wrong version changes nothing");
    expect(craftBundle(strGood, strRoot + QStringLiteral("/bad_png"), [](QJsonObject*) {}), "fixture: bundle with a broken reference image");
    {
        QFile f(strRoot + QStringLiteral("/bad_png/ref.png"));
        expect(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "fixture: ref.png rewritten");
        f.write("this is not a png");
    }
    expect(importVia(pRig, strRoot + QStringLiteral("/bad_png")), "import clicked (unreadable reference image)");
    pump(300);
    expect(pRig->pPage->hintShown().contains(QStringLiteral("读不出来")), "13: unreadable reference image: the hint says so", pRig->pPage->hintShown());
    fnNothingChanged("13: unreadable reference image changes nothing");
    // ---- 存不下（目标目录建不出来：路径中间有一段是文件）----
    {
        QFile f(strRoot + QStringLiteral("/afile.txt"));
        expect(f.open(QIODevice::WriteOnly), "fixture: a plain file");
        f.write("x");
    }
    expect(pRig->selectEntry(QStringLiteral("甲")) && openExtras(pRig), "node 甲 selected");
    pRig->strPickDir = strRoot + QStringLiteral("/afile.txt/sub");
    expect(clickName(pRig, "tplBundleExport"), "15: export clicked (unwritable target)");
    pump(200);
    expect(pRig->pPage->hintShown().contains(QStringLiteral("建不了目录")), "15: the hint says the folder can not be made", pRig->pPage->hintShown());
    // ---- 存时草稿里有没训练的改动：提示存的是线上那一份（评审 S4）----
    dragRoi(pRig, shrunkRoi(pRig->roiShape, 8.0));
    expect(pRig->pCtl->draft().dirty(), "fixture: 甲 has a dirty draft");
    pRig->strPickDir = strRoot + QStringLiteral("/bundle_dirty");
    expect(clickName(pRig, "tplBundleExport"), "S4: export clicked with a dirty draft");
    pump(200);
    expect(QFile::exists(strRoot + QStringLiteral("/bundle_dirty/template.json")), "S4: the bundle is still saved");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("没训练")), "S4: and the hint says the untrained draft is not in it", pRig->pPage->hintShown());
    pRig->pCtl->discardDraft();
    // ---- 文件框开着时改了马上重训的防抖到点（评审 I3）：到点也不许开训；取消后补上；装包成功时训练结果是包的、不是草稿的 ----
    expect(pRig->selectEntry(QStringLiteral("乙")) && openExtras(pRig), "node 乙 selected again");
    dragRoi(pRig, pRig->roiShape);   // 20261111 ZJH 草稿里有模型框（没有框训不了）
    pRig->pCtl->setLiveRetrain(true);
    pRig->pCtl->setDraftModelParam(QStringLiteral("numLevels"), 5);   // 20261111 ZJH 改一个建模参数：改了马上重训的防抖排上
    expect(pRig->pCtl->retrainScheduled(), "fixture: the retrain debounce is armed by a draft model param");
    int nDoneIn = pRig->nTrainDone;   // 20261111 ZJH 文件框开着前训练结束了几次
    bool bTrainedInBox = false;       // 20261111 ZJH 文件框开着期间有没有训起来
    pRig->fnInPick = [&] {
        pump(TemplatePageController::kRetrainDebounceMs + 500);   // 20261111 ZJH 框开着：防抖早该到点了
        bTrainedInBox = pRig->pCtl->busy() || pRig->nTrainDone != nDoneIn;
    };
    pRig->strPickDir.clear();   // 20261111 ZJH 取消
    expect(clickName(pRig, "tplBundleImport"), "I3: import clicked (cancelled)");
    expect(!bTrainedInBox, "I3: the debounce did not start a training while the file box was open");
    expect(pRig->pCtl->retrainScheduled(), "I3: cancelling re-arms the debounce that was held");
    expect(waitFor([&] { return pRig->nTrainDone > nDoneIn; }, 90000), "I3: and the held retrain then runs");
    pRig->settle();
    dragRoi(pRig, shrunkRoi(pRig->roiShape, 6.0));   // 20261111 ZJH 再拖一个不同的框（草稿赢了会训出这个框）
    pRig->pCtl->setDraftModelParam(QStringLiteral("numLevels"), 4);   // 20261111 ZJH 再改一次建模参数：又排上防抖
    expect(pRig->pCtl->retrainScheduled(), "fixture: the debounce is armed again");
    nDoneIn = pRig->nTrainDone;
    bTrainedInBox = false;
    pRig->strPickDir = strGood;
    expect(clickName(pRig, "tplBundleImport"), "I3: import clicked (accepted)");
    expect(!bTrainedInBox, "I3: no training started in the open box either");
    expect(waitTrained(pRig, nDoneIn), "I3: the import's own training ran");
    expect(pRig->paramMap(QStringLiteral("乙"), QStringLiteral("modelRoi")) == pRig->roiShape, "I3: the live box is the bundle's (the dragged box did not win)");
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("numLevels")) != QStringLiteral("4"), "I3: and the draft's model param did not win either", pRig->param(QStringLiteral("乙"), QStringLiteral("numLevels")));
    expect(!pRig->pCtl->versionRows().isEmpty() && pRig->pCtl->versionRows().first().strNote.contains(QStringLiteral("模板包参考图")), "I3: the newest version is the bundle's");
    pRig->pCtl->setLiveRetrain(false);
    pRig->fnInPick = nullptr;
    // ---- 包里多出的参数：训练后警告留在右栏（评审 S6），换条目就没了 ----
    expect(craftBundle(strGood, strRoot + QStringLiteral("/bundle_bogus"), [](QJsonObject* o) {
               QJsonObject oParams = o->value(QStringLiteral("params")).toObject();
               oParams.insert(QStringLiteral("bogusParam"), 7);
               o->insert(QStringLiteral("params"), oParams);
           }),
           "fixture: bundle with an unknown param");
    expect(pRig->selectEntry(QStringLiteral("丙")), "node 丙 selected");
    nDoneIn = pRig->nTrainDone;
    expect(importVia(pRig, strRoot + QStringLiteral("/bundle_bogus")), "import clicked (unknown param)");
    expect(waitTrained(pRig, nDoneIn), "trained");
    expect(importWarnText(pRig).contains(QStringLiteral("bogusParam")), "S6: the skipped param is named in the right column after training", importWarnText(pRig));
    expect(pRig->selectEntry(QStringLiteral("甲")), "other node selected");
    expect(importWarnText(pRig).isEmpty(), "S6: and the warning does not follow to another entry", importWarnText(pRig));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxbundleassets：装包落盘的目录（评审 I4）——bScoped 假 = 配方资产目录（assets/φ8/<工位>/），真 = 方案级工位（共享 assets/<工位>/）
// ============================================================================
int scenarioBundleAssets(const QString& strRoot, bool bScoped) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle, bScoped ? 2 : 1), "rig set up");
    const QString strBundle = strRoot + QStringLiteral("/bundle_j");
    expect(exportVia(pRig, QStringLiteral("甲"), QString(), strBundle), "bundle made");
    expect(pRig->selectEntry(QStringLiteral("乙")), "node 乙 selected");
    const int nDone0 = pRig->nTrainDone;
    expect(importVia(pRig, strBundle), "import clicked");
    expect(waitTrained(pRig, nDone0), "trained");
    const QString strRef = pRig->param(QStringLiteral("乙"), QStringLiteral("refImage"));
    const QString strWant = bScoped ? QStringLiteral("assets/%1/").arg(QString::fromLatin1(kSt)) : QStringLiteral("assets/φ8/%1/").arg(QString::fromLatin1(kSt));
    expect(strRef.startsWith(strWant) && QFile::exists(absRef(pRig, strRef)), bScoped ? "I4: a solution-scoped station's import lands in the shared assets" : "I4: the import lands in the recipe's own asset dir",
           strRef);
    expect(!bScoped || !QDir(absRef(pRig, QStringLiteral("assets/φ8"))).exists(), "I4: and nothing was written into the recipe's asset dir (scoped)");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxbundlectx：工作台的工位与模板页这一条对不上——标准形状 / 装包不换图、不留草稿、不训，点「训练」也被拦（评审 I9）
// ============================================================================
int scenarioBundleCtx(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strBundle = strRoot + QStringLiteral("/bundle_j");
    expect(exportVia(pRig, QStringLiteral("甲"), QString(), strBundle), "bundle made (export is not gated)");
    pRig->pPage->setContextStationFn([] { return QStringLiteral("OTHER"); });   // 20261111 ZJH 工作台上选的是别的工位
    expect(pRig->selectEntry(QStringLiteral("乙")) && openExtras(pRig), "node 乙 selected");
    const int nIdx0 = pRig->undoIndex();
    const int nDone0 = pRig->nTrainDone;
    const int nPick0 = pRig->nPickCalls;
    const auto fnBlocked = [&](const char* szWhat) {   // 20261111 ZJH 没训、没草稿、没换图、没写方案
        pump(400);
        expect(pRig->nTrainDone == nDone0 && !pRig->pCtl->busy() && !pRig->pCtl->draft().dirty() && pRig->pCtl->imageSource() == TplImageSource::Current && pRig->undoIndex() == nIdx0
                   && pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty(),
               szWhat);
        expect(pRig->pPage->hintShown().contains(QStringLiteral("没训练")), "and the hint says nothing was trained", pRig->pPage->hintShown());
    };
    expect(clickName(pRig, "tplBundleImport"), "9: import clicked on a mismatching station");
    fnBlocked("9: import on a mismatching station changes nothing");
    expect(pRig->nPickCalls == nPick0, "9: and it did not even open the file box");
    pRig->pPage->setStandardShapeAsker([](StandardShapeSpec* pSpec) { pSpec->strKind = QStringLiteral("circle"); pSpec->dSize = 100.0; return true; });
    expect(clickName(pRig, "tplStdShape"), "9: standard shape clicked on a mismatching station");
    fnBlocked("9: standard shape on a mismatching station changes nothing");
    dragRoi(pRig, pRig->roiShape);   // 20261111 ZJH 画个框（进草稿），点「训练」也被拦
    QPushButton* pTrain = pRig->pPage->trainButton();
    expect(pTrain && pTrain->isEnabled(), "fixture: the train button is on");
    if (pTrain) pTrain->click();
    pump(400);
    expect(pRig->nTrainDone == nDone0 && !pRig->pCtl->busy(), "9: the train button is gated in the controller too");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("没训练")), "9: with the same hint", pRig->pPage->hintShown());
    // ---- 闸放开：同一个草稿就能训（证明拦的是闸、不是别的）----
    pRig->pPage->setContextStationFn(nullptr);
    expect(trainByClick(pRig), "once the gate is lifted the same draft trains");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxmultibundle：多模板的存 / 装（评审 I10）——某一份存成包、单份的包装进某一份、某一份的包装进单份；B2：停用的不被训练 / 撤回重新打开
// ============================================================================
int scenarioMultiBundle(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    const QString strM = strRoot + QStringLiteral("/bundle_m");   // 20261111 ZJH 多#模板A 存的包
    const QString strS = strRoot + QStringLiteral("/bundle_s");   // 20261111 ZJH 单 存的包
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")) && openExtras(pRig), "template A selected");
    QPushButton* pExp = btnOf(pRig, "tplBundleExport");
    QPushButton* pImp = btnOf(pRig, "tplBundleImport");
    expect(pExp && pExp->isEnabled() && pImp && pImp->isEnabled(), "I10: export / import are on for one template of a multi-template node");
    expect(exportVia(pRig, QStringLiteral("多"), QStringLiteral("模板A"), strM), "I10: one template of a multi-template node saved as a bundle");
    // ---- 多#模板A 的包 → 单 ----
    expect(pRig->selectEntry(QStringLiteral("单")), "node 单 selected");
    int nDone = pRig->nTrainDone;
    expect(importVia(pRig, strM), "import clicked on 单");
    expect(waitTrained(pRig, nDone), "trained");
    expect(pRig->param(QStringLiteral("单"), QStringLiteral("refImage")).contains(QStringLiteral(".v1-")), "the multi-template bundle landed in the single node under a versioned name", pRig->param(QStringLiteral("单"), QStringLiteral("refImage")));
    expect(pRig->paramMap(QStringLiteral("单"), QStringLiteral("modelRoi")) == pRig->roiShape, "with its model box");
    // ---- 单 的包 → 多#模板B：只动 B 自己的几个字段，A 与 B 的名字 / 开关都不动 ----
    expect(exportVia(pRig, QStringLiteral("单"), QString(), strS), "the single node saved as a bundle");
    const QVector<TemplateItem> vec0 = tplItemsOf(pRig);   // 20261111 ZJH 装入前
    const QByteArray md5A0 = md5Of(absRef(pRig, vec0.value(0).strRefImage));
    const QMap<QString, QByteArray> mapAssets0 = snapshotAssets(pRig->strRecipes);
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板B")), "template B selected");
    nDone = pRig->nTrainDone;
    expect(importVia(pRig, strS), "import clicked on template B");
    expect(waitTrained(pRig, nDone), "trained");
    QVector<TemplateItem> vec = tplItemsOf(pRig);
    expect(vec.size() == 2 && vec[1].strName == QStringLiteral("模板B") && vec[1].bOn, "B keeps its name and its switch", vec.size() == 2 ? vec[1].strName : QString());
    expect(vec.size() == 2 && vec[1].strRefImage != vec0.value(1).strRefImage && vec[1].strRefImage.contains(QStringLiteral(".v")) && QFile::exists(absRef(pRig, vec[1].strRefImage)),
           "B got a new versioned reference image", vec.size() == 2 ? vec[1].strRefImage : QString());
    expect(vec.size() == 2 && vec[1].roiModel == pRig->roiShape, "and the bundle's model box");
    expect(vec.size() == 2 && vec[0].strRefImage == vec0.value(0).strRefImage && md5Of(absRef(pRig, vec[0].strRefImage)) == md5A0, "template A is untouched");
    QString strChanged;
    expect(assetsUnchanged(mapAssets0, pRig->strRecipes, &strChanged), "no existing file was overwritten", strChanged);
    // ---- B2：停用后改草稿训练 / 撤回——不被重新打开 ----
    expect(clickEnableBox(pRig), "B disabled");
    expect(!tplItemsOf(pRig).value(1).bOn, "fixture: B is off");
    dragRoi(pRig, shrunkRoi(pRig->roiShape, 5.0));
    expect(trainByClick(pRig), "B trained while disabled");
    expect(!tplItemsOf(pRig).value(1).bOn, "B2: training a disabled template does not switch it back on");
    const int nOldest = pRig->pCtl->versionRows().isEmpty() ? 1 : pRig->pCtl->versionRows().last().nVersion;   // 20261111 ZJH 最老的一版
    const int nRev0 = pRig->nRevertDone;
    expect(pRig->pCtl->revertTo(nOldest), "revert accepted");
    expect(waitFor([&] { return pRig->nRevertDone > nRev0; }, 60000), "revert finished");
    pRig->settle();
    expect(!tplItemsOf(pRig).value(1).bOn, "B2: reverting a disabled template does not switch it back on");
    // ---- 从没训练过的模板：第一次训练才把它打开 ----
    QPushButton* pAdd = nullptr;   // 20261111 ZJH 「新增模板」
    for (QPushButton* p : pRig->pPage->findChildren<QPushButton*>()) {
        if (p->text() == QStringLiteral("新增模板")) pAdd = p;
    }
    expect(pAdd && pAdd->isEnabled(), "the add-template button is on");
    if (pAdd) pAdd->click();
    pump(400);
    expect(tplItemsOf(pRig).size() == 3, "a third template was added", QString::number(tplItemsOf(pRig).size()));
    QString strKeyNew;   // 20261111 ZJH 新那一份的条目键
    for (const TemplateEntry& e : pRig->pCtl->entries().vecEntries) {
        if (e.strNode == QStringLiteral("多") && e.nTemplate == 2) strKeyNew = e.key();
    }
    expect(!strKeyNew.isEmpty() && pRig->pCtl->select(strKeyNew), "the new template selected");
    pump(300);
    expect(!tplItemsOf(pRig).value(2).bOn, "fixture: a freshly added template is off until it has been trained");
    dragRoi(pRig, pRig->roiShape);
    expect(trainByClick(pRig), "the never-trained template trained");
    expect(tplItemsOf(pRig).value(2).bOn, "B2: the first training of a never-trained template switches it on");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxrename：多模板改名——版本库跟着迁、草稿等跟着迁、一步撤销 / 重做都对得上；名字框不被右栏重建误提交（评审 I5 / I6 / I7）
// ============================================================================
int scenarioRename(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    expect(trainByClick(pRig), "template A trained (it gets a version table)");
    const TemplateEntry eOld = *pRig->pCtl->current();   // 20261111 ZJH 改名前的条目
    const int nVer0 = static_cast<int>(pRig->pCtl->versionRows().size());   // 20261111 ZJH 改名前版本表行数
    expect(nVer0 >= 2, "fixture: A has a legacy version and a training version", QString::number(nVer0));
    const QVariantMap roiUser = shrunkRoi(pRig->roiShape, 9.0);   // 20261111 ZJH 用户拖的一个框（草稿）
    dragRoi(pRig, roiUser);
    expect(pRig->pCtl->draft().bRoi && pRig->pCtl->draft().roi == roiUser, "fixture: A has a draft box");
    const qv::TemplateVersionStore store(pRig->strRecipes, QStringLiteral("assets"));   // 20261111 ZJH 版本库（直接看清单文件）
    expect(QFile::exists(store.manifestPath(eOld.strStation, eOld.fileKey())), "fixture: the manifest file of the old name exists");
    const int nIdx0 = pRig->undoIndex();
    // ---- 改名：版本表还在、清单文件搬到新名字下、草稿跟着 ----
    expect(renameByTyping(pRig, QStringLiteral("新甲")), "rename typed");
    const TemplateEntry* pNew = pRig->pCtl->current();
    expect(pNew && pNew->strTemplate == QStringLiteral("新甲"), "the selection followed the renamed entry");
    const QString strFileNew = pNew ? pNew->fileKey() : QString();
    expect(static_cast<int>(pRig->pCtl->versionRows().size()) == nVer0, "I7: the version table is still there after the rename", QString::number(pRig->pCtl->versionRows().size()));
    expect(!QFile::exists(store.manifestPath(eOld.strStation, eOld.fileKey())) && QFile::exists(store.manifestPath(eOld.strStation, strFileNew)), "I7: the manifest file moved to the new name");
    expect(pRig->pCtl->draft().bRoi && pRig->pCtl->draft().roi == roiUser, "I6: the draft followed the rename");
    expect(pRig->undoIndex() == nIdx0 + 1, "the rename is one undo step", QStringLiteral("%1 -> %2").arg(nIdx0).arg(pRig->undoIndex()));
    // ---- 撤销改名：名字、版本表、清单文件、草稿都回到改名前 ----
    QString strWhy;
    expect(pRig->pUndo->undo(&strWhy), "undo the rename", strWhy);
    pRig->settle();
    expect(tplItemsOf(pRig).value(0).strName == QStringLiteral("模板A"), "undo: the old name is back");
    expect(pRig->pCtl->current() && pRig->pCtl->current()->strTemplate == QStringLiteral("模板A"), "undo: and the selection is on it");
    expect(static_cast<int>(pRig->pCtl->versionRows().size()) == nVer0, "I6: undo keeps the version table", QString::number(pRig->pCtl->versionRows().size()));
    expect(QFile::exists(store.manifestPath(eOld.strStation, eOld.fileKey())) && !QFile::exists(store.manifestPath(eOld.strStation, strFileNew)), "I6: undo moves the manifest file back");
    expect(pRig->pCtl->draft().bRoi && pRig->pCtl->draft().roi == roiUser, "I6: undo keeps the draft (drag box, rename, undo: the box is still there)");
    // ---- 重做：又迁过去 ----
    expect(pRig->pUndo->redo(&strWhy), "redo the rename", strWhy);
    pRig->settle();
    expect(tplItemsOf(pRig).value(0).strName == QStringLiteral("新甲"), "redo: the new name is back");
    expect(static_cast<int>(pRig->pCtl->versionRows().size()) == nVer0, "redo keeps the version table", QString::number(pRig->pCtl->versionRows().size()));
    expect(!QFile::exists(store.manifestPath(eOld.strStation, eOld.fileKey())) && QFile::exists(store.manifestPath(eOld.strStation, strFileNew)), "redo moves the manifest file again");
    expect(pRig->pCtl->draft().bRoi && pRig->pCtl->draft().roi == roiUser, "redo keeps the draft");
    // ---- 改成一个名字下已有别人版本清单的：旧清单收成 .orphan，新名字不继承（评审 I7 同名继承）----
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板B")), "template B selected");
    TemplateEntry eKeep = *pRig->pCtl->current();   // 20261111 ZJH 借 B 的条目算「留名」这个名字下的清单路径
    eKeep.strTemplate = QStringLiteral("留名");
    {
        const QString strManifest = store.manifestPath(eKeep.strStation, eKeep.fileKey());   // 20261111 ZJH 伪造的别人的版本清单
        QDir().mkpath(QFileInfo(strManifest).absolutePath());
        QFile f(strManifest);
        expect(f.open(QIODevice::WriteOnly), "fixture: a leftover manifest of someone else");
        f.write(QStringLiteral("{\"entry\":\"%1\",\"versions\":[{\"v\":1,\"t\":0,\"user\":\"x\",\"note\":\"别人的\",\"kind\":\"train\",\"params\":{},\"files\":[]}]}").arg(eKeep.key()).toUtf8());
    }
    expect(renameByTyping(pRig, QStringLiteral("留名")), "B renamed to a name that has a leftover manifest");
    bool bInherited = false;   // 20261111 ZJH 新名字下的版本表里有没有「别人的」
    for (const TplVersionRow& row : pRig->pCtl->versionRows()) bInherited = bInherited || row.strNote.contains(QStringLiteral("别人的"));
    expect(!bInherited, "I7: the renamed template does not inherit the leftover manifest's versions");
    expect(manifestFiles(pRig->strRecipes, QStringLiteral("*orphan*")) == 1, "I7: the leftover manifest was set aside as an .orphan file", QString::number(manifestFiles(pRig->strRecipes, QStringLiteral("*orphan*"))));
    // ---- 名字敲到一半、右栏重建：不改名，名字框还是同一个、字还在（评审 I5）----
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("新甲")), "template 新甲 selected");
    QLineEdit* pEdit = pRig->pPage->findChild<QLineEdit*>(QStringLiteral("tplTplName"));
    expect(pEdit && shown(pRig, pEdit), "the name box is there");
    if (!pEdit) return 1;
    const int nIdx1 = pRig->undoIndex();
    pRig->pPage->window()->activateWindow();   // 20261111 ZJH S3c（评审 I5 用例偏弱）：先让窗口成为活动窗口，名字框才拿得到真焦点
    pEdit->setFocus(Qt::OtherFocusReason);
    pump(100);
    expect(pEdit->hasFocus(), "I5: the name box really has the focus (otherwise the focus-out path is not exercised)");
    QKeyEvent typed(QEvent::KeyPress, Qt::Key_X, Qt::NoModifier, QStringLiteral("半"));   // 20261111 ZJH 敲一个字（textEdited 由真按键发）
    QApplication::sendEvent(pEdit, &typed);
    const QString strTyped = pEdit->text();   // 20261111 ZJH 敲了之后框里的字
    expect(strTyped != QStringLiteral("新甲"), "fixture: a character was typed", strTyped);
    pRig->pCtl->refresh();   // 20261111 ZJH 右栏重建一轮（清单重列）
    pump(400);
    expect(pRig->pPage->findChild<QLineEdit*>(QStringLiteral("tplTplName")) == pEdit, "I5: the name box is the same widget after a right-column rebuild");
    expect(pEdit->text() == strTyped, "I5: and the half-typed text is still there", pEdit->text());
    expect(tplItemsOf(pRig).value(0).strName == QStringLiteral("新甲") && pRig->undoIndex() == nIdx1, "I5: nothing was renamed by the rebuild");
    // 20261111 ZJH 换到另一份：名字框换成那一份的名字，没有谁被改名
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("留名")), "template 留名 selected");
    pEdit = pRig->pPage->findChild<QLineEdit*>(QStringLiteral("tplTplName"));
    expect(pEdit && pEdit->text() == QStringLiteral("留名"), "I5: after switching the box shows the other template's name", pEdit ? pEdit->text() : QString());
    expect(tplItemsOf(pRig).value(0).strName == QStringLiteral("新甲") && tplItemsOf(pRig).value(1).strName == QStringLiteral("留名") && pRig->undoIndex() == nIdx1,
           "I5: and the half-typed text renamed nothing");
    // 20261111 ZJH S3c：有焦点、打了半截字，整行被藏起来（切到单份的「单」；hide 时有焦点的名字框发 editingFinished）——不许把半截名字当改名提交
    pEdit->setFocus(Qt::OtherFocusReason);
    pump(100);
    QKeyEvent typed2(QEvent::KeyPress, Qt::Key_Y, Qt::NoModifier, QStringLiteral("半"));
    QApplication::sendEvent(pEdit, &typed2);
    expect(pEdit->hasFocus() && pEdit->text() != QStringLiteral("留名"), "I5: fixture: the box has the focus and half-typed text", pEdit->text());
    expect(pRig->selectEntry(QStringLiteral("单")), "node 单 selected (the name row is hidden)");
    expect(tplItemsOf(pRig).value(0).strName == QStringLiteral("新甲") && tplItemsOf(pRig).value(1).strName == QStringLiteral("留名") && pRig->undoIndex() == nIdx1,
           "I5: hiding the row with a focused half-typed name renamed nothing");
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxbundlesplit / tpxmultisplit：钩子里的 recipes 目录与全局 Paths::recipes() 不同——存模板包必须按钩子目录找参考图（评审 I4c；原来的 exportTemplate 走全局路径会找不到）
// 这种夹具不能训练（算子按全局路径解析），所以只做存包与「参考图路径填着而文件不在」的说法
// ============================================================================
int scenarioBundleSplit(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle, 0, true), "rig set up");
    expect(QDir::cleanPath(pRig->strRecipes) != QDir::cleanPath(quartz::foundation::Paths::recipes()), "fixture: the hook's recipes dir differs from the global one");
    expect(!QFile::exists(QDir(quartz::foundation::Paths::recipes()).filePath(pRig->param(QStringLiteral("甲"), QStringLiteral("refImage")))), "fixture: the reference image is NOT under the global recipes dir");
    const QString strBundle = strRoot + QStringLiteral("/bundle_j");
    expect(exportVia(pRig, QStringLiteral("甲"), QString(), strBundle), "4c: export finds the reference image under the hook's recipes dir");
    expect(QFile::exists(strBundle + QStringLiteral("/ref.png")), "4c: the bundle has the reference image");
    // 20261111 ZJH 参考图路径填着、文件不在：说「文件不在」，不说「还没建过模」（评审 S7②）；选中时也说一句
    pRig->sol.stations[0].flow.node(QStringLiteral("丙"))->params.set(QStringLiteral("refImage"), QStringLiteral("assets/T3/gone.ref.png"));
    expect(pRig->selectEntry(QStringLiteral("乙")), "node 乙 selected");
    expect(pRig->selectEntry(QStringLiteral("丙")) && openExtras(pRig), "node 丙 selected (its reference image path is set, the file is gone)");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("参考图文件不在")), "S7: selecting says the reference image file is missing", pRig->pPage->hintShown());
    QPushButton* pExp = btnOf(pRig, "tplBundleExport");
    expect(pExp && !pExp->isEnabled() && pExp->toolTip().contains(QStringLiteral("参考图文件不在")) && !pExp->toolTip().contains(QStringLiteral("还没建过模")),
           "S7: the grey export button says the file is missing, not 'never modelled'", pExp ? pExp->toolTip() : QString());
    return g_nFails == 0 ? 0 : 1;
}

int scenarioMultiSplit(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi, 0, true), "rig set up");
    const QString strBundle = strRoot + QStringLiteral("/bundle_m");
    expect(exportVia(pRig, QStringLiteral("多"), QStringLiteral("模板A"), strBundle), "4c: a multi-template item's export finds its reference image under the hook's recipes dir");
    QFile f(strBundle + QStringLiteral("/template.json"));
    QJsonObject o;
    if (f.open(QIODevice::ReadOnly)) o = QJsonDocument::fromJson(f.readAll()).object();
    expect(o.value(QStringLiteral("params")).toObject().value(QStringLiteral("modelRoi")).toObject().contains(QStringLiteral("r1")), "4c: the bundle carries the item's own model box");
    expect(pRig->selectEntry(QStringLiteral("单")) && openExtras(pRig), "node 单 selected");
    QPushButton* pExp = btnOf(pRig, "tplBundleExport");
    expect(pExp && !pExp->isEnabled() && pExp->toolTip().contains(QStringLiteral("还没建过模")), "the blank single node says 'never modelled'", pExp ? pExp->toolTip() : QString());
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
        expect(nUndone == 1, "2: the standard shape (picture + box + training) is one undo step", QString::number(nUndone));   // 20261112 ZJH 修 B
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
    // ---- 转过的框（评审 I8）：体检量的是用户实际的旋转框，不是折成摆正范围的那一块。找一个「真框与折叠框结论不同」的转角框 ----
    QVariantMap roiRot;      // 20261111 ZJH 转角框（rect2 五键）
    ModelHealth hTrue, hFold;   // 20261111 ZJH 真框的结论、折叠成摆正范围的结论
    bool bFound = false;
    for (double dPhi : {1.5707963, 0.7853981}) {
        for (double dRow = 100.0; dRow <= 700.0 && !bFound; dRow += 20.0) {
            for (double dCol = 100.0; dCol <= 800.0 && !bFound; dCol += 20.0) {
                const QVariantMap m{{"row", dRow}, {"col", dCol}, {"phi", dPhi}, {"len1", 60.0}, {"len2", 12.0}};
                const quartz::abi::ModelBox b = quartz::abi::modelBoxOf(m);
                const QVariantMap fold{{"r1", b.dR1}, {"c1", b.dC1}, {"r2", b.dR2}, {"c2", b.dC2}};
                const ModelHealth hT = checkModelRoi(imgBig, m);
                const ModelHealth hF = checkModelRoi(imgBig, fold);
                if (hT.bValid && hF.bValid && hT.bWarn != hF.bWarn) { roiRot = m; hTrue = hT; hFold = hF; bFound = true; }
            }
        }
        if (bFound) break;
    }
    expect(bFound, "fixture: a rotated box whose true verdict differs from its folded (upright) one");
    if (bFound) {
        pRig->pCtl->onRoiDrawn(roiRot);
        pRig->settle();
        expect(healthText(pRig).contains(hTrue.strVerdict) && !healthText(pRig).contains(hFold.strVerdict), "8: a rotated box is measured as rotated (not as its upright fold)",
               healthText(pRig) + QStringLiteral(" | true: ") + hTrue.strVerdict + QStringLiteral(" | fold: ") + hFold.strVerdict);
        QLabel* pLabRot = labelOf(pRig, "tplHealth");
        expect(pLabRot && (pLabRot->property("level").toInt() == 2) == hTrue.bWarn, "8: and the colour follows the true verdict", pLabRot ? pLabRot->property("level").toString() : QString());
    }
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
    expect(pLabel && pLabel->text().contains(QStringLiteral("还没有模型")), "4: and the label says the concrete reason (no model yet)", pLabel ? pLabel->text() : QString());
    // ---- 训练出模型 ----
    pRig->pCtl->onRoiDrawn(pRig->roiShape);
    expect(trainByClick(pRig), "node trained (real backtest)");
    expect(pRig->selectEntry(QStringLiteral("乙")), "node reselected");
    expect(openExtras(pRig), "extras expanded");
    const QString strRef = pRig->param(QStringLiteral("乙"), QStringLiteral("refImage"));
    const QString strStem = stripLastExtension(absRef(pRig, strRef));   // 20261111 ZJH 模型资产主干名（按夹具的 recipes 目录，不走全局路径）
    QString strErr;
    // 20261111 ZJH 期望：逐层轮廓的读法（点数 / 折线数以它为准）。20261112 ZJH 走查 A：这份读法交回的已是摆在参考位置上的轮廓（不再是「与旧窗口逐字相同」的模型坐标系那份），
    // 位置另在下面逐层核（外接框中心 ≈ 摘要里的参考位置）
    const QVector<QVector<quartz::abi::OverlayItem>> vecLevels = loadModelContoursByLevel(strStem, &strErr);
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
        // 20261112 ZJH 走查 A：那一层的轮廓画在参考图上的参考位置（原来是模型坐标系：整体落在图外）——外接框中心 ≈ 训练摘要里的参考位置（重心 + 原点偏移），尺度与第 1 层同量级
        {
            QFile fSum(strStem + QStringLiteral(".model.json"));   // 20261112 ZJH 训练摘要
            expect(fSum.open(QIODevice::ReadOnly), "A: the model summary is readable");
            const QJsonObject oSum = QJsonDocument::fromJson(fSum.readAll()).object();
            const double dRefRow = oSum.value(QStringLiteral("domainCentroidRow")).toDouble() + oSum.value(QStringLiteral("originRow")).toDouble();   // 20261112 ZJH 参考位置（行）
            const double dRefCol = oSum.value(QStringLiteral("domainCentroidCol")).toDouble() + oSum.value(QStringLiteral("originCol")).toDouble();   // 20261112 ZJH 参考位置（列）
            bool bBox = false;
            double dMinX = 0, dMaxX = 0, dMinY = 0, dMaxY = 0;
            drawnPolylineBox(pRig, &bBox, &dMinX, &dMaxX, &dMinY, &dMaxY);
            expect(bBox, "A: the drawn level has polylines");
            if (bBox) {
                const QString strDetail = QStringLiteral("level %1: centre (row %2, col %3) vs reference (%4, %5), size %6 x %7")
                                              .arg(n).arg((dMinY + dMaxY) / 2).arg((dMinX + dMaxX) / 2).arg(dRefRow).arg(dRefCol).arg(dMaxX - dMinX).arg(dMaxY - dMinY);
                expect(std::abs((dMinY + dMaxY) / 2 - dRefRow) < 0.15 * 110.0 + 3.0 && std::abs((dMinX + dMaxX) / 2 - dRefCol) < 0.15 * 110.0 + 3.0,
                       "A: the level's contours are drawn at the reference position (not at the model origin outside the image)", strDetail);
                expect(dMaxX - dMinX > 0.75 * 110.0 && dMaxX - dMinX < 1.25 * 110.0, "A: and at the same scale as level 1 (the cross is 110 px wide)", strDetail);
            }
        }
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
    // ---- 评审 S1：看着某一层时收起「更多」区——回到平常画面（不卡在看层里）----
    if (pSlider) pSlider->setValue(1);
    pump(300);
    expect(pRig->pPage->levelView() == 1, "S1: fixture: the page is in the level view", QString::number(pRig->pPage->levelView()));
    QPushButton* pToggle = btnOf(pRig, "tplExtrasToggle");
    expect(pToggle && shown(pRig, pToggle), "S1: the toggle is there");
    if (pToggle) pToggle->click();   // 20261111 ZJH 收起
    pump(300);
    expect(!shown(pRig, btnOf(pRig, "tplBundleExport")), "S1: the more panel is collapsed");
    expect(pRig->pPage->levelView() == 0, "S1: collapsing the more panel leaves the level view", QString::number(pRig->pPage->levelView()));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxmulti：多模板改名 / 启停 / 新增 / 删除（项目 5）
// ============================================================================
int scenarioMulti(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    int nMultiEntries = 0;   // 20261111 ZJH S3 修：只数「多」的条目（夹具里还挂着单份的「单」）
    for (const TemplateEntry& e : pRig->pCtl->entries().vecEntries) nMultiEntries += e.strNode == QStringLiteral("多") ? 1 : 0;
    expect(nMultiEntries == 2, "two template entries listed for the multi-template node", QString::number(nMultiEntries));
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    QLineEdit* pEdit = pRig->pPage->findChild<QLineEdit*>(QStringLiteral("tplTplName"));
    QCheckBox* pOn = pRig->pPage->findChild<QCheckBox*>(QStringLiteral("tplTplOn"));
    expect(pEdit && shown(pRig, pEdit) && pEdit->text() == QStringLiteral("模板A"), "5: the name box shows the template's name", pEdit ? pEdit->text() : QString());
    expect(pOn && shown(pRig, pOn) && pOn->isChecked(), "5: the enable box is ticked");
    // ---- 多模板的某一份：存 / 装模板包都能用（评审 I10：不再整条拒绝；往返见 tpxmultibundle）----
    expect(openExtras(pRig), "5: extras expanded on a multi-template entry");
    QPushButton* pExpM = btnOf(pRig, "tplBundleExport");
    QPushButton* pImpM = btnOf(pRig, "tplBundleImport");
    expect(pExpM && pExpM->isEnabled() && pImpM && pImpM->isEnabled(), "5: export and import are on for one template of a multi-template node");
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
// 场景 tpxuntrainedon：没训练过的份不能「产线启用」（用户走查现象 C）
// 新增模板得到停用、没参考图的一份；右栏「产线启用」原来能直接勾上，之后整站装参数失败（「模板「X」训练失败：refImage 为空」）
// ============================================================================
int g_nLastMsgLevel = -1;   // 20261112 ZJH P1b：控制器最近一条提示的级别（0 成功 / 1 提示 / 2 警示 / 3 错误）

int scenarioUntrainedOn(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    QObject::connect(pRig->pCtl, &TemplatePageController::message, pRig->pCtl, [](const QString&, int nLevel) { g_nLastMsgLevel = nLevel; });
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    // ---- 训过的份：勾亮着、启停照旧（原有行为不变）----
    QCheckBox* pOn = pRig->pPage->findChild<QCheckBox*>(QStringLiteral("tplTplOn"));
    expect(pOn && shown(pRig, pOn) && pOn->isEnabled() && pOn->isChecked(), "C: a trained template's enable box is live and ticked");
    expect(clickEnableBox(pRig) && !tplItemsOf(pRig).value(0).bOn, "C: a trained template can still be disabled");
    expect(clickEnableBox(pRig) && tplItemsOf(pRig).value(0).bOn, "C: and enabled again");
    // ---- 新增一份：停用、没参考图；勾灰着并带悬停说明 ----
    QPushButton* pAdd = nullptr;   // 20261112 ZJH 按字找「新增模板」
    for (QPushButton* p : pRig->pPage->findChildren<QPushButton*>()) {
        if (p->text() == QStringLiteral("新增模板")) pAdd = p;
    }
    expect(pAdd && pAdd->isEnabled(), "C: the add-template button is on");
    if (pAdd) pAdd->click();
    pump(500);
    QVector<TemplateItem> vec = tplItemsOf(pRig);
    expect(vec.size() == 3 && vec[2].strRefImage.isEmpty() && !vec[2].bOn, "C: fixture: the new template is untrained and disabled", QString::number(vec.size()));
    expect(pRig->pCtl->current() && pRig->pCtl->current()->nTemplate == 2, "C: the new template is selected");
    pOn = pRig->pPage->findChild<QCheckBox*>(QStringLiteral("tplTplOn"));
    expect(pOn && shown(pRig, pOn) && !pOn->isChecked(), "C: the new template's enable box is shown and not ticked");
    expect(pOn && !pOn->isEnabled(), "C: the enable box of an untrained template is greyed out");
    expect(pOn && pOn->toolTip().contains(QStringLiteral("还没训练")), "C: and says why on hover", pOn ? pOn->toolTip() : QString("<no box>"));
    // ---- 程序化点击（控制器入口 / 勾的 clicked 信号）都不生效、方案不变、有提示 ----
    const int nIdx0 = pRig->undoIndex();
    QString strWhy;
    expect(!pRig->pCtl->setTemplateOn(true, &strWhy), "C: setTemplateOn(true) is refused for an untrained template");
    expect(strWhy.contains(QStringLiteral("还没训练")), "C: with the reason", strWhy);
    expect(g_nLastMsgLevel == 2, "C: and it is a warning (level 2), not an error", QString::number(g_nLastMsgLevel));   // 20261112 ZJH P1b：评审——拒绝启用不是出错，红色提示太重
    if (pOn) emit pOn->clicked(true);   // 20261112 ZJH 勾灰着点不了，但信号照发一遍：页面入口也不能放行
    pump(300);
    vec = tplItemsOf(pRig);
    expect(vec.size() == 3 && !vec[2].bOn, "C: the template stays disabled in the solution");
    expect(pRig->undoIndex() == nIdx0, "C: no undo step was recorded");
    pOn = pRig->pPage->findChild<QCheckBox*>(QStringLiteral("tplTplOn"));
    expect(pOn && !pOn->isChecked(), "C: the box bounced back to unticked");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("还没训练")), "C: and the page hint tells why", pRig->pPage->hintShown());
    // ---- 训练通过后自动启用，勾亮；撤销训练后又回到停用 + 勾灰（撤销不能绕过这道闸）----
    dragRoi(pRig, pRig->roiShape);
    expect(trainByClick(pRig), "C: the new template trained");
    vec = tplItemsOf(pRig);
    expect(vec.size() == 3 && !vec[2].strRefImage.isEmpty() && vec[2].bOn, "C: training enabled it", QString::number(vec.size()));
    pOn = pRig->pPage->findChild<QCheckBox*>(QStringLiteral("tplTplOn"));
    expect(pOn && pOn->isEnabled() && pOn->isChecked(), "C: after training the enable box is live and ticked");
    expect(pRig->pUndo->undo(&strWhy), "C: undo the training", strWhy);
    pRig->settle();
    vec = tplItemsOf(pRig);
    bool bNoUntrainedOn = true;   // 20261112 ZJH 没有「启用着却没训练」的份
    for (const TemplateItem& it : vec) bNoUntrainedOn = bNoUntrainedOn && !(it.bOn && it.strRefImage.isEmpty());
    expect(bNoUntrainedOn && vec.size() == 3 && vec[2].strRefImage.isEmpty() && !vec[2].bOn, "C: undoing the training never leaves an enabled untrained template");
    pOn = pRig->pPage->findChild<QCheckBox*>(QStringLiteral("tplTplOn"));
    expect(pOn && !pOn->isEnabled() && !pOn->isChecked(), "C: and the box is greyed again");
    expect(pRig->pUndo->redo(&strWhy), "C: redo the training", strWhy);
    pRig->settle();
    vec = tplItemsOf(pRig);
    expect(vec.size() == 3 && vec[2].bOn && !vec[2].strRefImage.isEmpty(), "C: redo brings the trained, enabled template back");
    // ---- 20261112 ZJH P1b I4：已经启用着却没训练的份（老方案 / 导入 / 手改清单里留下的）：右栏红字说清、勾亮着、能直接取消启用 ----
    vec[2].strRefImage.clear();   // 20261112 ZJH 这一份：启用着、没有参考图
    vec[2].bOn = true;
    pRig->sol.station(QString::fromLatin1(kSt))->flow.node(QStringLiteral("多"))->params.set(keyTemplates(), serializeTemplates(vec));
    pRig->pCtl->refresh();
    expect(pRig->selectEntry(QStringLiteral("多"), vec[2].strName), "C: the enabled-but-untrained template selected");
    QLabel* pWarn = labelOf(pRig, "tplTplWarn");
    expect(pWarn && shown(pRig, pWarn) && pWarn->text().contains(QStringLiteral("还没训练")), "C: the right column says in red that it is enabled but not trained", pWarn ? pWarn->text() : QString("<no label>"));
    pOn = pRig->pPage->findChild<QCheckBox*>(QStringLiteral("tplTplOn"));
    expect(pOn && shown(pRig, pOn) && pOn->isEnabled() && pOn->isChecked(), "C: the box stays live and ticked so the user can cancel the enabling");
    expect(clickEnableBox(pRig), "C: the enable box clicked (cancel the enabling)");
    vec = tplItemsOf(pRig);
    expect(vec.size() == 3 && !vec[2].bOn, "C: the template is disabled now");
    // 20261112 ZJH 这一份是测试里直接改方案造出来的（栈外写入）：栈先清空，取消启用就是栈上唯一的一步
    expect(pRig->pUndo->canUndo() && pRig->pUndo->undoText().contains(QStringLiteral("停用")), "C: cancelling the enabling is an undo step", pRig->pUndo->undoText());
    pWarn = labelOf(pRig, "tplTplWarn");
    expect(!pWarn || !shown(pRig, pWarn), "C: and the red line is gone", pWarn ? pWarn->text() : QString());
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 场景 tpxfollowmulti：真评估器端到端——模板页红色模型框不跟着第一个结果走（用户走查现象 E；20261112 ZJH P1b 重写）
// 夹具：训练图 = 居中一个十字；眼前这张图 = 两个十字并排（训练位置那个被抠掉一小块、分数略低；右移一整幅图宽那个完好、分数最高）。
// 一：缺省 numMatches=1，主评估只报右边那个、别处那件靠多找才发现——红框在每一次状态变化的当场（imageReady / changed 信号里）都不能离开线上原位（含多找还没回来的窗口）；
//    不拖直接训练训的是线上模型区。二：示教了穴位、图上只有右边一个十字（nCount == 1，不靠「找到不止一个」）——红框同样不跟
// ============================================================================
int scenarioFollowMulti(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("甲")), "node 甲 selected");
    const HalconCpp::HImage imgOne = pRig->hoPinned;   // 20261112 ZJH 夹具参考图（480 × 360，十字居中）
    const double dRowC = (pRig->roiShape.value(QStringLiteral("r1")).toDouble() + pRig->roiShape.value(QStringLiteral("r2")).toDouble()) / 2.0;   // 20261112 ZJH 模型框中心（匹配结果就报它）
    const double dColC = (pRig->roiShape.value(QStringLiteral("c1")).toDouble() + pRig->roiShape.value(QStringLiteral("c2")).toDouble()) / 2.0;
    const double dWidth = static_cast<double>(imgOne.Width().L());   // 20261112 ZJH 第二个十字比第一个右移一幅图宽
    const double dBg = imgOne.GetGrayval(2, 2).D();                   // 20261112 ZJH 夹具的底色
    // 20261112 ZJH P1b：先经页面把甲训成 v2——线上才有训练摘要（红框平移要用训练时定位点的位置），不然「跟着挪」根本不会发生，用例就钉不住
    dragRoi(pRig, shrunkRoi(pRig->roiShape, 4.0));
    expect(trainByClick(pRig), "fixture: 甲 trained on the one-cross image");
    const QVariantMap roiOnline = pRig->paramMap(QStringLiteral("甲"), QStringLiteral("modelRoi"));   // 20261112 ZJH 线上模型框（训练图上的坐标）
    // 20261112 ZJH 两个十字并排：左边的（训练位置）被抠掉一小块、分数略低；右边的（右移一整幅图宽）完好、分数最高——
    // 缺省 numMatches=1 时主评估只报右边那个（不靠「两件同分取靠前」这种偶然）；别处那件（左边的）只有多找那一次才发现
    HalconCpp::HRegion notch;
    notch.GenRectangle1(dRowC - 8.0, dColC + 38.0, dRowC + 8.0, dColC + 52.0);
    const HalconCpp::HImage imgLeft = imgOne.PaintRegion(notch, dBg, "fill");
    const HalconCpp::HImage imgTwo = HalconCpp::HImage(imgLeft.ConcatObj(imgOne)).TileImages(2, "horizontal");
    // ---- 一：节点只找 1 个（缺省）、别处那件靠多找发现：红框任何时刻都不跟着第一个结果走（含多找还没回来的窗口）----
    // 20261112 ZJH 夹具里的图小、评估快，主评估与多找几乎同时回来，按时间轮询抓不到窗口——改成挂在控制器的 imageReady / changed 上：每次状态变化当场（信号同步触发）
    // 看一眼红框，改前主评估一回来（nCount=1）框就平移到右边那个，那一刻就会被抓到
    const auto pSeen = std::make_shared<bool>(false);   // 20261112 ZJH 有没有哪一刻红框离开过线上原位（信号槽里也要用，放堆上）
    const auto fnWatch = [pRig, pSeen, roiOnline] { if (pRig->pCtl->displayRoi() != roiOnline) *pSeen = true; };
    QObject::connect(pRig->pCtl, &TemplatePageController::imageReady, pRig->pCtl, fnWatch);
    QObject::connect(pRig->pCtl, &TemplatePageController::changed, pRig->pCtl, fnWatch);
    bool& bShiftSeen = *pSeen;   // 20261112 ZJH 下面沿用这个名字
    pRig->hoPinned = imgTwo;
    pRig->pCtl->setImageSource(TplImageSource::Current);
    expect(waitFor([&] {
        if (pRig->pCtl->displayRoi() != roiOnline) bShiftSeen = true;   // 20261112 ZJH 每 20 ms 看一眼：改前主评估一回来（nCount=1）框就平移到右边那个
        const EvalOutcome& o = pRig->pCtl->lastEval();
        return o.bRan && o.bFound && !o.bMultiPending;
    }, 40000), "one: the online model finds a part on the two-cross image and the multi check comes back");
    pRig->settle();
    expect(pRig->pCtl->lastEval().nCount == 1, "one: numMatches=1 so the main evaluation reports one instance", QString::number(pRig->pCtl->lastEval().nCount));
    expect(std::abs(pRig->pCtl->lastEval().dX - (dColC + dWidth)) < 3.0, "one: the first result is the intact (right) cross, not the one at the training position", QString::number(pRig->pCtl->lastEval().dX));
    expect(!pRig->pCtl->lastEval().vecOthers.isEmpty(), "one: the multi check found the other cross", QString::number(pRig->pCtl->lastEval().vecOthers.size()));
    expect(!bShiftSeen, "E: at no moment (not even while the multi-instance check was out) did the drawn box follow the first result");
    expect(pRig->pCtl->displayRoi() == roiOnline, "E: and at the end it is the online model area");
    // ---- 不拖直接训练：训练候选的模型框就是线上的（走查里按挪过的框建了模）----
    expect(!pRig->pCtl->draft().bRoi, "fixture: nothing was dragged");
    expect(trainByClick(pRig), "E: training without dragging a box works on the two-cross image");
    expect(pRig->paramMap(QStringLiteral("甲"), QStringLiteral("modelRoi")) == roiOnline, "E: and trains the online model area, not a box shifted onto another part");
    // ---- 二：示教了穴位、图上只有一件（nCount == 1，不靠「找到不止一个」）：红框同样不跟——这是穴位守卫独立成立的证据 ----
    const HalconCpp::HImage imgBlank = imgOne.ScaleImage(0.0, dBg);   // 20261112 ZJH 一张纯底色的图
    const HalconCpp::HImage imgRight = HalconCpp::HImage(imgBlank.ConcatObj(imgOne)).TileImages(2, "horizontal");   // 20261112 ZJH 只有右边（右移了一幅图宽）一个十字
    qv::StationDef* pSt = pRig->sol.station(QString::fromLatin1(kSt));
    qv::FlowNode* pNode = pSt ? pSt->flow.node(QStringLiteral("甲")) : nullptr;
    expect(pNode != nullptr, "fixture: node 甲 is in the solution");
    if (!pNode) return 1;
    pNode->params.set(QStringLiteral("numMatches"), 4);
    pNode->params.set(QStringLiteral("cavities"), QStringLiteral("[{\"r\":%1,\"c\":%2}]").arg(dRowC).arg(dColC + dWidth));
    pRig->hoPinned = imgRight;
    pRig->pCtl->setImageSource(TplImageSource::Current);
    bShiftSeen = false;
    expect(waitFor([&] {
        if (pRig->pCtl->displayRoi() != roiOnline) bShiftSeen = true;
        const EvalOutcome& o = pRig->pCtl->lastEval();
        return o.bRan && o.bFound && !o.bMultiPending;
    }, 40000), "cavity: the online model finds the part");
    pRig->settle();
    expect(pRig->pCtl->lastEval().nCount == 1, "cavity: exactly one instance found", QString::number(pRig->pCtl->lastEval().nCount));
    expect(std::abs(pRig->pCtl->lastEval().dX - (dColC + dWidth)) < 3.0, "cavity: the node reports that part (far from the training position) as the first result", QString::number(pRig->pCtl->lastEval().dX));
    expect(!bShiftSeen && pRig->pCtl->displayRoi() == roiOnline, "E: with taught cavities and a single instance the drawn box still stays on the online model area");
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
    if (pRig->pPage->toolButton(TplTool::Box)) pRig->pPage->toolButton(TplTool::Box)->click();   // 20261111 ZJH 点模型框工具
    pump(200);
    dragRoi(pRig, roiFile);   // 20261111 ZJH 用户路径：视图松手发 roiDrawn，页面接到后交控制器进草稿
    pRig->settle();
    expect(pRig->pCtl->draft().bRoi && pRig->pCtl->displayRoi() == roiFile, "7-model: a box drawn on the picture lands in the draft");
    // ---- ③ 定搜索范围：「搜索框」工具，画了马上生效、一步撤销 ----
    QPushButton* pSearch = pRig->pPage->toolButton(TplTool::Search);
    expect(pSearch && shown(pRig, pSearch) && pSearch->isEnabled(), "7-search: the search box tool is there and on");
    if (pSearch) pSearch->click();
    pump(200);
    expect(pRig->pCtl->tool() == TplTool::Search, "7-search: clicking it switches the tool");
    const int nIdxS = pRig->undoIndex();
    const QVariantMap roiSearch{{"r1", 50.0}, {"c1", 60.0}, {"r2", 300.0}, {"c2", 420.0}};
    dragRoi(pRig, roiSearch);   // 20261111 ZJH 用户路径：在图上拖出搜索框（视图 roiDrawn → 页面 → 控制器）
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("searchMode")) == QStringLiteral("roi") && pRig->paramMap(QStringLiteral("乙"), QStringLiteral("searchRoi")) == roiSearch, "7-search: it takes effect at once (no training needed)");
    expect(pRig->undoIndex() == nIdxS + 1, "7-search: as one undo step");
    // ---- ④ 挡掉不要的地方：掩模工具与涂抹条 ----
    QPushButton* pMask = pRig->pPage->toolButton(TplTool::Mask);
    expect(pMask && shown(pRig, pMask) && pMask->isEnabled(), "7-mask: the mask tool is there and on");
    if (pMask) pMask->click();
    pump(300);
    expect(pRig->pPage->maskBarShown(), "7-mask: clicking it opens the paint bar");
    expect(pRig->pPage->setMaskColorUi(MaskColor::DontCare) && pRig->pPage->setMaskModeUi(TemplatePage::MaskMode::Rect), "7-mask: 'don't care' colour and the rectangle mode can be picked");
    const QVariantMap roiMask{{"r1", 188.0}, {"c1", 238.0}, {"r2", 212.0}, {"c2", 262.0}};   // 20261111 ZJH 圆心处一小块
    dragRoi(pRig, roiMask);   // 20261111 ZJH 用户路径：在图上拖出一块不关注的区域
    expect(pRig->pCtl->draft().bMask, "7-mask: the painted block lands in the draft as a mask");
    // ---- ⑤ 完成建模：「训练」，参考图存下来、状态变已训练 ----
    QPushButton* pBox = pRig->pPage->toolButton(TplTool::Box);
    if (pBox) pBox->click();
    pump(300);
    expect(trainByClick(pRig), "7-commit: the train button trains the template (the working image becomes the reference image)");
    const QString strRef = pRig->param(QStringLiteral("乙"), QStringLiteral("refImage"));
    expect(!strRef.isEmpty() && QFile::exists(pRig->strRecipes + QLatin1Char('/') + strRef), "7-commit: the reference image was saved", strRef);
    const QString strMaskFile = pRig->param(QStringLiteral("乙"), QStringLiteral("maskFile"));   // 20261111 ZJH 训练后的掩模文件
    expect(!strMaskFile.isEmpty() && QFile::exists(absRef(pRig, strMaskFile)), "7-commit: the mask entered the training (a mask file is in the model)", strMaskFile);
    expect(pRig->paramMap(QStringLiteral("乙"), QStringLiteral("modelRoi")) == roiFile, "7-commit: and the model box is the one drawn on the picture");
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
    // ---- 评审 S5：现场改模板只用当前帧——装包 / 标准形状要换图，提前灰并说原因 ----
    pRig->pCtl->setCurrentFrameOnly(true);
    pump(300);
    expect(pRig->selectEntry(QStringLiteral("乙")) && openExtras(pRig), "S5: node 乙 selected again");
    QPushButton* pImpS = btnOf(pRig, "tplBundleImport");
    QPushButton* pStdS = btnOf(pRig, "tplStdShape");
    expect(pImpS && !pImpS->isEnabled() && pImpS->toolTip().contains(QStringLiteral("现场改模板")), "S5: import is grey with the reason in current-frame-only mode", pImpS ? pImpS->toolTip() : QString());
    expect(pStdS && !pStdS->isEnabled() && pStdS->toolTip().contains(QStringLiteral("现场改模板")), "S5: so is standard shape", pStdS ? pStdS->toolTip() : QString());
    pRig->pCtl->setCurrentFrameOnly(false);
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
// 20261111 ZJH S3 复审修复（review_s3b）的场景：N1 文件键碰撞 / N2 撤销链 / N3 零偏移装包 / N5 重复存包 / N6 草稿与包图脱钩 / 建议项
// ============================================================================

int redoAll(TpxRig* pRig, int nMax);   // 20261112 ZJH S3d：前向声明（定义在后面 S3d 那段）
// 20261111 ZJH S3c：版本表签名（版本号 + 说明，新到旧）——比较「是不是同一份历史」
QString versionSig(TpxRig* pRig) {
    QStringList lstSig;   // 20261111 ZJH 每行一项
    for (const TplVersionRow& row : pRig->pCtl->versionRows()) lstSig << QString::number(row.nVersion) + QLatin1Char(':') + row.strNote;
    return lstSig.join(QLatin1Char('|'));
}

// 20261111 ZJH S3c：点「新增模板」（用户路径）；交回点了没有
bool clickAddTemplate(TpxRig* pRig) {
    for (QPushButton* pBtn : pRig->pPage->findChildren<QPushButton*>()) {   // 20261111 ZJH 按字找
        if (pBtn->text() == QStringLiteral("新增模板") && pBtn->isEnabled()) {
            pBtn->click();
            pump(400);
            return true;
        }
    }
    return false;
}

// 20261111 ZJH S3c：点「删除模板」两下（第一下进待确认、第二下才删）；交回点了没有
bool clickRemoveTemplate(TpxRig* pRig) {
    QPushButton* pDel = pRig->pPage->removeButton();   // 20261111 ZJH 删除按钮
    if (!pDel || !pDel->isEnabled()) return false;
    pDel->click();
    pump(100);
    pDel->click();
    pump(400);
    return true;
}

// 20261111 ZJH S3c：撤到撤销栈回到 nIdx（最多 nMax 步）；交回撤了几步
int undoDownTo(TpxRig* pRig, int nIdx, int nMax) {
    int nUndone = 0;   // 20261111 ZJH 撤了几步
    QString strWhy;    // 20261111 ZJH 撤不动的原因
    while (pRig->undoIndex() > nIdx && nUndone < nMax) {
        if (!pRig->pUndo->undo(&strWhy)) break;
        ++nUndone;
        pRig->settle();
    }
    return nUndone;
}

// 20261111 ZJH S3c：当前多模板清单里的模板名（按顺序）
QStringList tplNamesOf(TpxRig* pRig) {
    QStringList lstNames;
    for (const TemplateItem& it : tplItemsOf(pRig)) lstNames << it.strName;
    return lstNames;
}

// ---------------------------------------------------------------------------- N1：文件键碰撞
// 场景 tpxrenamekeys：只差大小写改名不动自己的版本史；净化后落在同一个版本文件的改名被拒（评审 N1）
int scenarioRenameKeys(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    expect(renameByTyping(pRig, QStringLiteral("Mark")), "A renamed to Mark");
    expect(trainByClick(pRig), "Mark trained once");
    expect(trainByClick(pRig), "Mark trained twice");
    const int nVer0 = static_cast<int>(pRig->pCtl->versionRows().size());   // 20261111 ZJH 改名前版本表行数
    const QString strSig0 = versionSig(pRig);                                // 20261111 ZJH 改名前的版本表签名
    expect(nVer0 >= 3, "fixture: Mark has a legacy version and two training versions", QString::number(nVer0));
    // ---- ① 只差大小写：Mark → mark ----
    const int nIdx0 = pRig->undoIndex();
    expect(renameByTyping(pRig, QStringLiteral("mark")), "Mark renamed to mark");
    expect(tplItemsOf(pRig).value(0).strName == QStringLiteral("mark"), "the case-only rename went through");
    expect(versionSig(pRig) == strSig0, "N1: a case-only rename keeps the version table", versionSig(pRig));
    expect(manifestFiles(pRig->strRecipes, QStringLiteral("*orphan*")) == 0, "N1: and no .orphan manifest is produced");
    expect(pRig->undoIndex() == nIdx0 + 1, "the rename is one undo step");
    QString strWhy;
    expect(pRig->pUndo->undo(&strWhy), "undo the case-only rename", strWhy);
    pRig->settle();
    expect(tplItemsOf(pRig).value(0).strName == QStringLiteral("Mark") && versionSig(pRig) == strSig0, "N1: undo brings Mark and its version table back", versionSig(pRig));
    expect(pRig->pUndo->redo(&strWhy), "redo the case-only rename", strWhy);
    pRig->settle();
    expect(tplItemsOf(pRig).value(0).strName == QStringLiteral("mark") && versionSig(pRig) == strSig0, "N1: redo keeps the version table", versionSig(pRig));
    expect(manifestFiles(pRig->strRecipes, QStringLiteral("*orphan*")) == 0, "N1: still no .orphan manifest");
    // ---- ② 另一份改成只差大小写的名字：落在同一个版本文件，被拒；名字框回到真名字；mark 的版本不动 ----
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板B")), "template B selected");
    pRig->pPage->toolButton(TplTool::Mask)->click();   // 20261111 ZJH 点掩模工具（评审建议 8：被拒的改名不该白收掉涂抹会话）
    pump(300);
    expect(pRig->pPage->maskBarShown(), "fixture: the mask bar is open before the rejected rename");
    const int nIdx1 = pRig->undoIndex();
    expect(renameByTyping(pRig, QStringLiteral("mArk")), "B renamed to mArk (same version file as mark)");
    expect(tplNamesOf(pRig) == QStringList({QStringLiteral("mark"), QStringLiteral("模板B")}) && pRig->undoIndex() == nIdx1, "N1: the colliding rename is refused", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(pRig->pPage->hintShown().contains(QStringLiteral("同一个版本文件")), "N1: and the hint names the reason", pRig->pPage->hintShown());
    QLineEdit* pEdit = pRig->pPage->findChild<QLineEdit*>(QStringLiteral("tplTplName"));
    expect(pEdit && pEdit->text() == QStringLiteral("模板B"), "N1: the name box goes back to the real name", pEdit ? pEdit->text() : QString());
    expect(pRig->pPage->maskBarShown(), "suggestion 8: a refused rename does not close the mask session");
    expect(manifestFiles(pRig->strRecipes, QStringLiteral("*orphan*")) == 0, "N1: no .orphan after the refused rename");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("mark")), "mark selected");
    expect(versionSig(pRig) == strSig0, "N1: mark's version table is untouched by the refused rename", versionSig(pRig));
    // ---- 净化碰撞：「A B」与「A_B」落在同一个版本文件 ----
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板B")), "template B selected again");
    expect(renameByTyping(pRig, QStringLiteral("A B")), "B renamed to 'A B'");
    expect(trainByClick(pRig), "'A B' trained once");
    expect(trainByClick(pRig), "'A B' trained twice");
    const QString strSigAB = versionSig(pRig);
    const int nVerAB = static_cast<int>(pRig->pCtl->versionRows().size());
    expect(nVerAB >= 3, "fixture: 'A B' has a version table", QString::number(nVerAB));
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("mark")), "mark selected again");
    const int nIdx2 = pRig->undoIndex();
    expect(renameByTyping(pRig, QStringLiteral("A_B")), "mark renamed to A_B (same version file as 'A B')");
    expect(tplNamesOf(pRig) == QStringList({QStringLiteral("mark"), QStringLiteral("A B")}) && pRig->undoIndex() == nIdx2, "N1: the sanitising collision is refused", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(pRig->pPage->hintShown().contains(QStringLiteral("A B")), "N1: and the hint names the live template it collides with", pRig->pPage->hintShown());
    expect(manifestFiles(pRig->strRecipes, QStringLiteral("*orphan*")) == 0, "N1: no .orphan after the sanitising collision");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("A B")), "'A B' selected");
    expect(versionSig(pRig) == strSigAB, "N1: 'A B' keeps its own history", versionSig(pRig));
    return g_nFails == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------- N2：撤销链
// 场景 tpxhistorychain：「模板」改名 → 新增（又取到「模板」）→ 训练 → 连撤 / 重做，各自的历史不串（评审 N2①）
int scenarioHistoryChain(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    expect(renameByTyping(pRig, QStringLiteral("模板")), "A renamed to the name the next added template will take");
    expect(trainByClick(pRig), "trained once");
    expect(trainByClick(pRig), "trained twice");
    const QString strSigOrig = versionSig(pRig);   // 20261111 ZJH 原模板的历史
    expect(pRig->pCtl->versionRows().size() >= 3, "fixture: the original has a version table", QString::number(pRig->pCtl->versionRows().size()));
    const int nIdx0 = pRig->undoIndex();
    expect(renameByTyping(pRig, QStringLiteral("X")), "renamed to X");
    expect(versionSig(pRig) == strSigOrig, "fixture: X carries the history");
    expect(clickAddTemplate(pRig), "a template was added");
    QString strNewName;   // 20261111 ZJH 新加的那一份取到的名字
    for (const TemplateItem& it : tplItemsOf(pRig)) {
        if (it.strName != QStringLiteral("X") && it.strName != QStringLiteral("模板B")) strNewName = it.strName;
    }
    expect(!strNewName.isEmpty(), "fixture: the added template has a name", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(pRig->selectEntry(QStringLiteral("多"), strNewName), "the added template selected");
    dragRoi(pRig, pRig->roiShape);
    expect(trainByClick(pRig), "the added template trained");
    const QString strSigNew = versionSig(pRig);   // 20261111 ZJH 新那一份自己的历史
    expect(strSigNew != strSigOrig, "fixture: the new template's history differs from the original's");
    // ---- 连撤到改名之前：原模板名字回来、版本表是它自己的 ----
    const int nUndone = undoDownTo(pRig, nIdx0, 12);
    expect(pRig->undoIndex() == nIdx0, "all steps since the rename were undone", QStringLiteral("%1 steps, index %2 vs %3").arg(nUndone).arg(pRig->undoIndex()).arg(nIdx0));
    expect(tplNamesOf(pRig) == QStringList({QStringLiteral("模板"), QStringLiteral("模板B")}), "N2: the original name is back", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板")), "the original selected");
    expect(versionSig(pRig) == strSigOrig, "N2: and its version table is its own, not the added template's", versionSig(pRig));
    // ---- 连重做：X 带着原历史，新加的那份带着它自己的 ----
    QString strWhy;
    int nRedone = 0;
    while (pRig->pUndo->redo(&strWhy) && nRedone < 12) {
        ++nRedone;
        pRig->settle();
    }
    expect(pRig->undoIndex() > nIdx0, "redo went forward again", QString::number(nRedone));
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("X")), "X selected after redo");
    expect(versionSig(pRig) == strSigOrig, "N2: after redo X still carries the original history", versionSig(pRig));
    expect(pRig->selectEntry(QStringLiteral("多"), strNewName), "the added template selected after redo");
    expect(versionSig(pRig) == strSigNew, "N2: and the added template its own", versionSig(pRig));
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxdeletehistory：删掉有历史的模板 → 新增（取到同名）→ 训练 → 撤新增、撤删除：历史还在（评审 N2②）
int scenarioDeleteHistory(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板B")), "template B selected");
    expect(renameByTyping(pRig, QStringLiteral("模板")), "B renamed to the name the next added template will take");
    expect(trainByClick(pRig), "trained once");
    expect(trainByClick(pRig), "trained twice");
    const QString strSigOrig = versionSig(pRig);
    expect(pRig->pCtl->versionRows().size() >= 3, "fixture: it has a version table", QString::number(pRig->pCtl->versionRows().size()));
    const int nIdx0 = pRig->undoIndex();
    expect(clickRemoveTemplate(pRig), "the template with history was deleted");
    expect(tplNamesOf(pRig) == QStringList({QStringLiteral("模板A")}), "fixture: only A is left", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(clickAddTemplate(pRig), "a template was added");
    QString strNewName;
    for (const TemplateItem& it : tplItemsOf(pRig)) {
        if (it.strName != QStringLiteral("模板A")) strNewName = it.strName;
    }
    expect(!strNewName.isEmpty(), "fixture: the added template has a name");
    expect(pRig->selectEntry(QStringLiteral("多"), strNewName), "the added template selected");
    dragRoi(pRig, pRig->roiShape);
    expect(trainByClick(pRig), "the added template trained");
    const QString strSigNewT = versionSig(pRig);   // 20261112 ZJH S3d：新那一份自己的历史（重做方向核对用）
    const int nUndone = undoDownTo(pRig, nIdx0, 12);
    expect(pRig->undoIndex() == nIdx0, "undo went back before the delete", QStringLiteral("%1 steps, index %2 vs %3").arg(nUndone).arg(pRig->undoIndex()).arg(nIdx0));
    expect(tplNamesOf(pRig) == QStringList({QStringLiteral("模板A"), QStringLiteral("模板")}), "the deleted template is back", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板")), "the restored template selected");
    expect(versionSig(pRig) == strSigOrig, "N2: the restored template has its history again", versionSig(pRig));
    // ---- 20261112 ZJH S3d（评审 R1 说「没跑重做方向」）：连重做到底，新那一份是它自己的历史、原来那份的历史还在 .orphan 里（没被新那份接手）----
    const int nRedone = redoAll(pRig, 12);
    expect(nRedone >= 3, "redo went forward again", QString::number(nRedone));
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板")), "the added template selected after redo");
    expect(versionSig(pRig) == strSigNewT, "after redo the added template has its own history (not the deleted one's)", versionSig(pRig));
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxaddskip：盘上留着某个名字的版本清单（它的模板早已不在）——新增模板不能取这个名字去接手别人的历史（评审 N2；控制器给 addTemplateItem 接的取名回调）
int scenarioAddSkip(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    TemplateEntry eGhost = *pRig->pCtl->current();   // 20261111 ZJH 借 A 的条目算「模板」这个名字对应的清单路径
    eGhost.strTemplate = QStringLiteral("模板");
    const qv::TemplateVersionStore store(pRig->strRecipes, QStringLiteral("assets"));
    const QString strManifest = store.manifestPath(eGhost.strStation, eGhost.fileKey());   // 20261111 ZJH 遗留清单
    QDir().mkpath(QFileInfo(strManifest).absolutePath());
    {
        QFile f(strManifest);
        expect(f.open(QIODevice::WriteOnly), "fixture: a leftover manifest of a template that no longer exists");
        f.write(QStringLiteral("{\"entry\":\"%1\",\"versions\":[{\"v\":1,\"t\":0,\"user\":\"x\",\"note\":\"别人的\",\"kind\":\"train\",\"params\":{},\"files\":[]}]}").arg(eGhost.key()).toUtf8());
    }
    expect(clickAddTemplate(pRig), "a template was added");
    expect(!tplNamesOf(pRig).contains(QStringLiteral("模板")), "N2: the new template does not take a name whose manifest is left on disk", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(tplNamesOf(pRig).size() == 3, "fixture: a third template exists", QString::number(tplNamesOf(pRig).size()));
    // ---- 改名到一个名字，它的版本清单位置上躺着的清单记的是别的活条目（模板A）：拒绝，不去接手它的历史 ----
    TemplateEntry eZ = *pRig->pCtl->current();
    eZ.strTemplate = QStringLiteral("Z");
    const QString strManifestZ = store.manifestPath(eZ.strStation, eZ.fileKey());
    QDir().mkpath(QFileInfo(strManifestZ).absolutePath());
    {
        QFile f(strManifestZ);
        expect(f.open(QIODevice::WriteOnly), "fixture: a manifest at Z's place that records the live template A");
        f.write(QStringLiteral("{\"entry\":\"%1\",\"versions\":[{\"v\":1,\"t\":0,\"user\":\"x\",\"note\":\"A的\",\"kind\":\"train\",\"params\":{},\"files\":[]}]}").arg(QString::fromLatin1(kSt) + QStringLiteral("/多#模板A")).toUtf8());
    }
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板B")), "template B selected");
    const int nIdx0 = pRig->undoIndex();
    expect(renameByTyping(pRig, QStringLiteral("Z")), "B renamed to Z");
    expect(!tplNamesOf(pRig).contains(QStringLiteral("Z")) && pRig->undoIndex() == nIdx0, "N1: a name whose manifest place records another live template is refused", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(pRig->pPage->hintShown().contains(QStringLiteral("模板A")), "N1: and the hint names that live template", pRig->pPage->hintShown());
    expect(QFile::exists(strManifestZ) && manifestFiles(pRig->strRecipes, QStringLiteral("*orphan*")) == 0, "N1: and that manifest was neither taken over nor set aside");
    return g_nFails == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------- N3：多模板装零偏移包撤掉原点
int scenarioMultiOrigin(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    const QString strBundle = strRoot + QStringLiteral("/bundle_b");   // 20261111 ZJH 模板B（没设原点）存的包：偏移 0
    expect(exportVia(pRig, QStringLiteral("多"), QStringLiteral("模板B"), strBundle), "bundle of B (no origin) made");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    pRig->pCtl->onOriginClicked(200.0, 250.0);   // 20261111 ZJH 点一个定位点（进草稿）
    expect(trainByClick(pRig), "A trained with an origin");
    expect(tplItemsOf(pRig).value(0).bHasOrigin, "fixture: A has an origin now");
    const int nDone0 = pRig->nTrainDone;
    expect(importVia(pRig, strBundle), "import clicked on A");
    expect(waitTrained(pRig, nDone0), "trained");
    expect(!tplItemsOf(pRig).value(0).bHasOrigin, "N3: a zero-offset bundle clears the old origin of that template");
    // 20261112 ZJH S3d（评审未证实）：写空原点之后线上参数与新版本的快照要对得上——状态字是 vN，不是「未登记」
    const QString strPillKey = pRig->pCtl->current() ? pRig->pCtl->current()->key() : QString();
    expect(pRig->pCtl->pillOf(strPillKey).startsWith(QLatin1Char('v')), "the status word after the origin was cleared is a version, not 'unregistered'", pRig->pCtl->pillOf(strPillKey));
    return g_nFails == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------- N5：重复存包不留旧掩模
int scenarioBundleRepack(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strBundle = strRoot + QStringLiteral("/bundle_repack");
    expect(pRig->selectEntry(QStringLiteral("甲")), "node 甲 selected");
    HalconCpp::HRegion hoMask;     // 20261111 ZJH 十字中心一小块
    hoMask.GenRectangle1(170.0, 230.0, 190.0, 250.0);
    HalconCpp::HRegion hoNone;     // 20261111 ZJH 空区域（清掉）
    hoNone.GenEmptyRegion();
    pRig->pCtl->setMaskLayers(hoMask, hoNone, QStringLiteral("test mask"));
    expect(trainByClick(pRig), "甲 trained with a mask");
    expect(!pRig->param(QStringLiteral("甲"), QStringLiteral("maskFile")).isEmpty(), "fixture: 甲 has a mask file");
    expect(exportVia(pRig, QStringLiteral("甲"), QString(), strBundle), "bundle with a mask saved");
    expect(QFile::exists(strBundle + QStringLiteral("/mask.hobj")), "fixture: the bundle holds the mask");
    pRig->pCtl->setMaskLayers(hoNone, hoNone, QStringLiteral("clear mask"));
    expect(trainByClick(pRig), "甲 retrained without the mask");
    expect(pRig->param(QStringLiteral("甲"), QStringLiteral("maskFile")).isEmpty(), "fixture: the mask is cleared");
    expect(exportVia(pRig, QStringLiteral("甲"), QString(), strBundle), "saved again into the same folder");
    expect(!QFile::exists(strBundle + QStringLiteral("/mask.hobj")), "N5: the old mask file was removed from the folder");
    expect(pRig->selectEntry(QStringLiteral("乙")), "node 乙 selected");
    const int nDone0 = pRig->nTrainDone;
    expect(importVia(pRig, strBundle), "import clicked");
    expect(waitTrained(pRig, nDone0), "trained");
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("maskFile")).isEmpty(), "N5: the imported template has no mask");
    return g_nFails == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------- N6：装包草稿与包图脱钩
int scenarioBundleStale(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strGood = strRoot + QStringLiteral("/bundle_good");
    expect(exportVia(pRig, QStringLiteral("甲"), QString(), strGood), "good bundle made");
    // 20261111 ZJH 一个训不出来的包：参考图是一张没有任何轮廓的灰图
    expect(craftBundle(strGood, strRoot + QStringLiteral("/bundle_gray"), [](QJsonObject*) {}), "fixture: gray bundle");
    {
        HalconCpp::HImage hoGray;
        hoGray.GenImageConst("byte", 360, 480);
        hoGray.WriteImage("png", 0, (strRoot + QStringLiteral("/bundle_gray/ref.png")).toStdString().c_str());
    }
    expect(pRig->selectEntry(QStringLiteral("乙")), "node 乙 selected");
    int nDone = pRig->nTrainDone;
    expect(importVia(pRig, strRoot + QStringLiteral("/bundle_gray")), "the gray bundle imported");
    pRig->settle();
    expect(pRig->nTrainDone > nDone, "the training ended");
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty(), "fixture: nothing was trained (the gray image has no shape)");
    expect(pRig->pCtl->draft().dirty(), "fixture: the bundle's draft is still there");
    // ---- 看别的条目再回来：图已退回，草稿还是包里的——点训练被拒并说原因 ----
    expect(pRig->selectEntry(QStringLiteral("甲")), "other node selected");
    expect(pRig->selectEntry(QStringLiteral("乙")), "back to 乙");
    expect(pRig->pCtl->imageSource() != TplImageSource::Generated, "fixture: the bundle's picture is gone after the switch");
    nDone = pRig->nTrainDone;
    QPushButton* pTrain = pRig->pPage->trainButton();
    expect(pTrain && pTrain->isEnabled(), "fixture: the train button is on");
    if (pTrain) pTrain->click();
    pump(500);
    expect(pRig->nTrainDone == nDone && !pRig->pCtl->busy(), "N6: training the bundle's draft on another picture is refused");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("模板包")), "N6: and the hint says why (load the bundle again or discard the draft)", pRig->pPage->hintShown());
    expect(pRig->pCtl->draft().dirty(), "N6: the draft is left alone");
    // ---- 重新装好包：能训 ----
    nDone = pRig->nTrainDone;
    expect(importVia(pRig, strGood), "the good bundle imported");
    expect(waitTrained(pRig, nDone), "trained");
    expect(!pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty(), "installing the bundle again trains");
    return g_nFails == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------- 建议 2：看层中装包回到平常画面
int scenarioBundleLevel(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strBundle = strRoot + QStringLiteral("/bundle_j");
    expect(exportVia(pRig, QStringLiteral("甲"), QString(), strBundle), "bundle made");
    expect(pRig->selectEntry(QStringLiteral("乙")), "node 乙 selected");
    dragRoi(pRig, pRig->roiShape);
    expect(trainByClick(pRig), "乙 trained (it has a model with levels now)");
    expect(pRig->selectEntry(QStringLiteral("乙")) && openExtras(pRig), "乙 reselected, extras open");
    QSlider* pSlider = pRig->pPage->findChild<QSlider*>(QStringLiteral("tplLevelSlider"));
    expect(pSlider && pSlider->isEnabled(), "fixture: the level slider is on");
    if (!pSlider) return 1;
    pSlider->setValue(1);
    pump(300);
    expect(pRig->pPage->levelView() == 1, "fixture: in the level view", QString::number(pRig->pPage->levelView()));
    expect(importVia(pRig, strBundle), "import clicked while viewing a level");
    expect(pRig->pPage->levelView() == 0, "suggestion 2: importing leaves the level view", QString::number(pRig->pPage->levelView()));
    pRig->settle();
    return g_nFails == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------- 建议 5：文件框开着时清单变了——存包 / 装包都作罢
int scenarioBundleNested(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    {   // 20261111 ZJH 再挂一份「模板C」：参考图抄 A 的，模型框收小，用来分辨存出来的是哪一份
        QVector<TemplateItem> vec = tplItemsOf(pRig);
        TemplateItem itC = vec.value(0);
        itC.strName = QStringLiteral("模板C");
        itC.strRefImage = QStringLiteral("assets/%1/多_模板C.ref.png").arg(QString::fromLatin1(kSt));
        itC.roiModel = shrunkRoi(pRig->roiShape, 20.0);
        QFile::copy(absRef(pRig, vec.value(0).strRefImage), absRef(pRig, itC.strRefImage));
        vec << itC;
        pRig->sol.stations[0].flow.node(QStringLiteral("多"))->params.set(keyTemplates(), serializeTemplates(vec));
        pRig->pCtl->refresh();
    }
    expect(tplItemsOf(pRig).size() == 3, "fixture: three templates");
    // ---- 存包：文件框开着时删掉了前面的一份（序号移位）——不许存成另一份，作罢并提示 ----
    const QString strOut = strRoot + QStringLiteral("/bundle_nested");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板B")) && openExtras(pRig), "template B selected");
    pRig->strPickDir = strOut;
    pRig->fnInPick = [&] {   // 20261111 ZJH 文件框开着时：选中 A 并删掉它（B 的序号 1 → 0，原来的序号 1 变成 C）
        pRig->pCtl->select(QString::fromLatin1(kSt) + QStringLiteral("/多#模板A"));
        pRig->pCtl->removeTemplate();
    };
    expect(clickName(pRig, "tplBundleExport"), "export clicked");
    pRig->fnInPick = nullptr;
    pump(300);
    expect(!QFile::exists(strOut + QStringLiteral("/template.json")), "suggestion 5: the export did not write another template's bundle");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("作罢")), "suggestion 5: and says it was dropped", pRig->pPage->hintShown());
    expect(tplItemsOf(pRig).size() == 2, "fixture: A was removed while the box was open", QString::number(tplItemsOf(pRig).size()));
    // ---- 装包：文件框开着时选中的那一份被删掉——作罢，不留草稿，不训练 ----
    const QString strBundle = strRoot + QStringLiteral("/bundle_ok");
    expect(exportVia(pRig, QStringLiteral("多"), QStringLiteral("模板B"), strBundle), "bundle made");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板C")) && openExtras(pRig), "template C selected");
    const int nIdx0 = pRig->undoIndex();
    const int nDone0 = pRig->nTrainDone;
    pRig->strPickDir = strBundle;
    pRig->fnInPick = [&] { pRig->pCtl->removeTemplate(); };   // 20261111 ZJH 文件框开着时删掉选中的 C
    const int nIdxBox = pRig->undoIndex();
    expect(clickName(pRig, "tplBundleImport"), "import clicked");
    pRig->fnInPick = nullptr;
    pump(400);
    expect(pRig->pPage->hintShown().contains(QStringLiteral("作罢")), "suggestion 5: the import was dropped", pRig->pPage->hintShown());
    expect(pRig->nTrainDone == nDone0 && !pRig->pCtl->busy() && !pRig->pCtl->draft().dirty() && pRig->pCtl->imageSource() != TplImageSource::Generated, "suggestion 5: no draft, no training, no picture change");
    expect(pRig->undoIndex() == nIdxBox + 1 && nIdx0 + 1 == pRig->undoIndex(), "only the removal was recorded");
    // ---- 装包：文件框开着时整个方案被换掉（reset）——作罢 ----
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板B")) && openExtras(pRig), "template B selected again");
    pRig->strPickDir = strBundle;
    pRig->fnInPick = [&] { pRig->pCtl->reset(); };
    expect(clickName(pRig, "tplBundleImport"), "import clicked (reset in the box)");
    pRig->fnInPick = nullptr;
    pump(400);
    expect(pRig->pPage->hintShown().contains(QStringLiteral("作罢")), "suggestion 5: the import after a reset was dropped", pRig->pPage->hintShown());
    return g_nFails == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------- 建议 1 / 3 / 4：装包训练后来源切训练图、右栏警告的清除与多模板丢弃的参数、没图时的文案
int scenarioBundleMisc(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strGood = strRoot + QStringLiteral("/bundle_j");
    expect(exportVia(pRig, QStringLiteral("甲"), QString(), strGood), "bundle made");
    expect(craftBundle(strGood, strRoot + QStringLiteral("/bundle_bogus"), [](QJsonObject* o) {
               QJsonObject oParams = o->value(QStringLiteral("params")).toObject();
               oParams.insert(QStringLiteral("bogusParam"), 7);
               o->insert(QStringLiteral("params"), oParams);
           }),
           "fixture: bundle with an unknown param");
    // ---- 建议 4：来源选了「合成 / 装入的图」却没有图：文案说「合成 / 装入的图」 ----
    expect(pRig->selectEntry(QStringLiteral("乙")), "node 乙 selected");
    pRig->pCtl->setImageSource(TplImageSource::Generated);
    expect(pRig->pCtl->imageLabel().contains(QStringLiteral("装入")), "suggestion 4: the no-picture text covers loaded bundle images", pRig->pCtl->imageLabel());
    pRig->pCtl->setImageSource(TplImageSource::Current);
    // ---- 建议 1：装包训练成功后来源切到训练图，之后改了建模参数能马上重训 ----
    int nDone = pRig->nTrainDone;
    expect(importVia(pRig, strRoot + QStringLiteral("/bundle_bogus")), "import clicked (unknown param)");
    expect(waitTrained(pRig, nDone), "trained");
    expect(pRig->pCtl->imageSource() == TplImageSource::Train, "suggestion 1: after the bundle trained the picture is the training image", QString::number(static_cast<int>(pRig->pCtl->imageSource())));
    pRig->pCtl->setLiveRetrain(true);
    pRig->pCtl->setDraftModelParam(QStringLiteral("numLevels"), 5);
    expect(pRig->pCtl->retrainScheduled(), "suggestion 1: and a draft change retrains right away again");
    pRig->pCtl->setLiveRetrain(false);
    pRig->pCtl->discardDraft();
    // ---- 建议 3：警告在换条目再回来、撤销装包后清掉 ----
    expect(importWarnText(pRig).contains(QStringLiteral("bogusParam")), "fixture: the warning is up", importWarnText(pRig));
    expect(pRig->selectEntry(QStringLiteral("甲")) && pRig->selectEntry(QStringLiteral("乙")), "switched away and back");
    expect(importWarnText(pRig).isEmpty(), "suggestion 3: the warning is gone after switching away and back", importWarnText(pRig));
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxmultidropped：多模板那一份装包时节点级建模参数用不上——差异的进右栏警告，与节点现值相同的不提（建议 3）
int scenarioMultiDropped(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    const QString strBundle = strRoot + QStringLiteral("/bundle_s");
    // 20261111 ZJH 一个带了层数 7 的包（节点现值是缺省）：从「单」存一个包，再把 numLevels 改成 7
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    expect(exportVia(pRig, QStringLiteral("多"), QStringLiteral("模板A"), strBundle), "bundle made");
    expect(craftBundle(strBundle, strRoot + QStringLiteral("/bundle_levels"), [](QJsonObject* o) {
               QJsonObject oParams = o->value(QStringLiteral("params")).toObject();
               oParams.insert(QStringLiteral("numLevels"), 7);
               o->insert(QStringLiteral("params"), oParams);
           }),
           "fixture: bundle with numLevels 7");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板B")), "template B selected");
    int nDone = pRig->nTrainDone;
    expect(importVia(pRig, strBundle), "import clicked (plain bundle)");
    expect(waitTrained(pRig, nDone), "trained");
    expect(importWarnText(pRig).isEmpty(), "suggestion 3: parameters equal to the node's current values are not warned about", importWarnText(pRig));
    nDone = pRig->nTrainDone;
    expect(importVia(pRig, strRoot + QStringLiteral("/bundle_levels")), "import clicked (numLevels 7)");
    expect(waitTrained(pRig, nDone), "trained");
    expect(importWarnText(pRig).contains(QStringLiteral("numLevels")), "suggestion 3: a node-level modelling parameter that differs is named in the warning", importWarnText(pRig));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 20261112 ZJH S3d（review_s3c）的场景：R1 删没训练过的份的撤销 / 重做 / R2 改名迁移失败 / R3 重做删除收不走 / 建议 1、2、4、6 / 两个存活变异
// ============================================================================

// 20261112 ZJH S3d：整套版本库里 strFileKey 的清单路径（assets 前缀，夹具缺省）
QString manifestPathOf(TpxRig* pRig, const QString& strFileKey) {
    const qv::TemplateVersionStore store(pRig->strRecipes, QStringLiteral("assets"));   // 20261112 ZJH 版本库
    return store.manifestPath(QString::fromLatin1(kSt), strFileKey);
}

// 20261112 ZJH S3d：全部重做到底（最多 nMax 步）；交回重做了几步
int redoAll(TpxRig* pRig, int nMax) {
    int nRedone = 0;   // 20261112 ZJH 重做了几步
    QString strWhy;    // 20261112 ZJH 重做不动的原因
    while (nRedone < nMax && pRig->pUndo->redo(&strWhy)) {
        ++nRedone;
        pRig->settle();
    }
    return nRedone;
}

// 场景 tpxdeletefresh：删掉一份没训练过的模板 → 新增（取到同名）→ 训练 → 连撤到删除之前 → 连重做（评审 R1）
int scenarioDeleteFresh(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板B")), "template B selected");
    expect(renameByTyping(pRig, QStringLiteral("模板")), "B renamed to the name the next added template will take (B was never trained: no manifest)");
    const int nIdx0 = pRig->undoIndex();
    expect(clickRemoveTemplate(pRig), "the never-trained template was deleted");
    expect(tplNamesOf(pRig) == QStringList({QStringLiteral("模板A")}), "fixture: only A is left", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(clickAddTemplate(pRig), "a template was added");
    expect(tplNamesOf(pRig).contains(QStringLiteral("模板")), "fixture: the added template took the deleted name", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板")), "the added template selected");
    dragRoi(pRig, pRig->roiShape);
    expect(trainByClick(pRig), "the added template trained");
    const QString strSigNew = versionSig(pRig);   // 20261112 ZJH 新那一份自己的历史
    expect(!strSigNew.isEmpty(), "fixture: the added template has a version table");
    // ---- 连撤到删除之前：恢复回来那份没训练过——版本表必须是空的，不能读到新那份的 v1 ----
    const int nUndone = undoDownTo(pRig, nIdx0, 12);
    expect(pRig->undoIndex() == nIdx0, "undo went back before the delete", QStringLiteral("%1 steps, index %2 vs %3").arg(nUndone).arg(pRig->undoIndex()).arg(nIdx0));
    expect(tplNamesOf(pRig) == QStringList({QStringLiteral("模板A"), QStringLiteral("模板")}), "the deleted template is back", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板")), "the restored template selected");
    expect(pRig->pCtl->versionRows().isEmpty(), "R1: the restored never-trained template has no version table (it must not read the added one's v1)", versionSig(pRig));
    // ---- 连重做到底：新那份带着它自己的版本表，盘上没有多余的 .orphan 把它的历史带走 ----
    const int nRedone = redoAll(pRig, 12);
    expect(nRedone >= 3, "redo went forward again", QString::number(nRedone));
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板")), "the added template selected after redo");
    expect(versionSig(pRig) == strSigNew, "R1: after redo the added template has its own version table", versionSig(pRig));
    expect(manifestFiles(pRig->strRecipes, QStringLiteral("*orphan*")) == 0, "R1: and no .orphan carried its history away", QString::number(manifestFiles(pRig->strRecipes, QStringLiteral("*orphan*"))));
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxrenamefail：改名时版本清单迁不动（原清单坏了）——方案改名回滚、不登记撤销、不说「已重命名」、原因看得到（评审 R2）
int scenarioRenameFail(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    expect(trainByClick(pRig), "A trained (it has a manifest)");
    const TemplateEntry eA = *pRig->pCtl->current();
    const QString strManifest = manifestPathOf(pRig, eA.fileKey());   // 20261112 ZJH A 的清单
    expect(QFile::exists(strManifest), "fixture: A has a manifest");
    {   // 20261112 ZJH 把它写成非法 JSON（迁移读不了它）
        QFile f(strManifest);
        expect(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "fixture: manifest rewritable");
        f.write("this is { not json");
    }
    const int nIdx0 = pRig->undoIndex();
    expect(renameByTyping(pRig, QStringLiteral("X")), "A renamed to X (the manifest can not be moved)");
    expect(tplNamesOf(pRig) == QStringList({QStringLiteral("模板A"), QStringLiteral("模板B")}), "R2: the rename was rolled back (name unchanged)", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(pRig->undoIndex() == nIdx0, "R2: no undo step was recorded", QStringLiteral("%1 -> %2").arg(nIdx0).arg(pRig->undoIndex()));
    {
        QFile f(strManifest);
        QByteArray ba;
        if (f.open(QIODevice::ReadOnly)) ba = f.readAll();
        expect(ba == QByteArray("this is { not json"), "R2: A's manifest is exactly as it was", QString::fromUtf8(ba));
    }
    expect(manifestFiles(pRig->strRecipes, QStringLiteral("*orphan*")) == 0, "R2: nothing was set aside");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("版本清单")) && !pRig->pPage->hintShown().contains(QStringLiteral("已重命名")), "R2: the hint is the failure reason, not 'renamed'", pRig->pPage->hintShown());
    QLineEdit* pEdit = pRig->pPage->findChild<QLineEdit*>(QStringLiteral("tplTplName"));
    expect(pEdit && pEdit->text() == QStringLiteral("模板A"), "R2: the name box shows the real name", pEdit ? pEdit->text() : QString());
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxdeleteredofail：重做「删除」时那份清单收不走（被占用）——整步失败，那份还在（评审 R3）
int scenarioDeleteRedoFail(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
#ifndef _WIN32
    return 0;   // 20261112 ZJH 用「独占打开文件」造收不走，只在 Windows 上
#else
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板B")), "template B selected");
    expect(renameByTyping(pRig, QStringLiteral("模板")), "B renamed");
    expect(trainByClick(pRig), "trained once");
    const TemplateEntry eB = *pRig->pCtl->current();
    const QString strManifest = manifestPathOf(pRig, eB.fileKey());
    const int nIdx0 = pRig->undoIndex();
    expect(clickRemoveTemplate(pRig), "deleted (its manifest was set aside)");
    expect(clickAddTemplate(pRig), "a template was added (it took the same name)");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板")), "the added template selected");
    dragRoi(pRig, pRig->roiShape);
    expect(trainByClick(pRig), "the added template trained (a new manifest at the same place)");
    undoDownTo(pRig, nIdx0, 12);
    expect(pRig->undoIndex() == nIdx0 && tplNamesOf(pRig).contains(QStringLiteral("模板")), "fixture: back before the delete, the original manifest restored", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(QFile::exists(strManifest), "fixture: the manifest is in place");
    // 20261112 ZJH 独占打开这份清单（不许共享，rename 会被拒），再重做「删除」
    HANDLE hLock = CreateFileW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(strManifest).utf16()), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    expect(hLock != INVALID_HANDLE_VALUE, "fixture: the manifest is held open exclusively");
    QString strWhy;
    const bool bRedo = pRig->pUndo->redo(&strWhy);
    pRig->settle();
    expect(!bRedo, "R3: redoing the delete fails when its manifest can not be set aside", strWhy);
    expect(tplNamesOf(pRig).contains(QStringLiteral("模板")) && pRig->undoIndex() == nIdx0, "R3: and the template is still there (the step did not half-happen)", tplNamesOf(pRig).join(QLatin1Char(',')));
    if (hLock != INVALID_HANDLE_VALUE) CloseHandle(hLock);
    expect(pRig->pUndo->redo(&strWhy), "once the file is free the redo goes through", strWhy);
    pRig->settle();
    expect(!tplNamesOf(pRig).contains(QStringLiteral("模板")), "and the template is deleted", tplNamesOf(pRig).join(QLatin1Char(',')));
    return g_nFails == 0 ? 0 : 1;
#endif
}

// 场景 tpxdeleteowner：清单里记的条目键不是被删这一份——删除不收走它（评审建议 6）
int scenarioDeleteOwner(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板B")), "template B selected");
    expect(renameByTyping(pRig, QStringLiteral("模板")), "B renamed");
    expect(trainByClick(pRig), "trained");
    const TemplateEntry eB = *pRig->pCtl->current();
    const QString strManifest = manifestPathOf(pRig, eB.fileKey());
    {   // 20261112 ZJH 把清单里记的条目键改成别的模板的（共用资产目录而配方分开清单时可能撞上）
        QFile f(strManifest);
        QJsonObject o;
        if (f.open(QIODevice::ReadOnly)) o = QJsonDocument::fromJson(f.readAll()).object();
        f.close();
        o.insert(QStringLiteral("entry"), QString::fromLatin1(kSt) + QStringLiteral("/别的节点#别人"));
        expect(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "fixture: manifest rewritable");
        f.write(QJsonDocument(o).toJson());
    }
    expect(clickRemoveTemplate(pRig), "the template was deleted");
    expect(!tplNamesOf(pRig).contains(QStringLiteral("模板")), "fixture: it is gone from the list");
    expect(QFile::exists(strManifest), "suggestion 6: a manifest that records someone else is left in place", strManifest);
    expect(manifestFiles(pRig->strRecipes, QStringLiteral("*orphan*")) == 0, "suggestion 6: and was not set aside");
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxownerunknown：目标名字下的清单没记条目键（老格式）——属主不明，不收走，改名拒绝并说原因（评审建议 4）
int scenarioOwnerUnknown(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板B")), "template B selected");
    TemplateEntry eQ = *pRig->pCtl->current();
    eQ.strTemplate = QStringLiteral("Q");
    const QString strManifest = manifestPathOf(pRig, eQ.fileKey());
    QDir().mkpath(QFileInfo(strManifest).absolutePath());
    {
        QFile f(strManifest);
        expect(f.open(QIODevice::WriteOnly), "fixture: a manifest without an entry key (old format)");
        f.write("{\"versions\":[{\"v\":1,\"t\":0,\"user\":\"x\",\"note\":\"old\",\"kind\":\"train\",\"params\":{},\"files\":[]}]}");
    }
    const int nIdx0 = pRig->undoIndex();
    expect(renameByTyping(pRig, QStringLiteral("Q")), "B renamed to Q");
    expect(!tplNamesOf(pRig).contains(QStringLiteral("Q")) && pRig->undoIndex() == nIdx0, "suggestion 4: a name whose manifest has an unknown owner is refused", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(pRig->pPage->hintShown().contains(QStringLiteral("没有记属主")), "suggestion 4: and the hint says the owner is unknown", pRig->pPage->hintShown());
    expect(QFile::exists(strManifest) && manifestFiles(pRig->strRecipes, QStringLiteral("*orphan*")) == 0, "suggestion 4: the manifest was neither taken over nor set aside");
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxstdshapeundo：标准形状训练 → 撤销训练 → 撤销那一步框 → 在训练图 / 调机图上新拖框——训练不被拒（评审建议 1：N6 标记残留）
int scenarioStdShapeUndo(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("乙")), "node 乙 selected");
    pRig->pPage->setStandardShapeAsker([](StandardShapeSpec* pSpec) { pSpec->strKind = QStringLiteral("circle"); pSpec->dSize = 100.0; return true; });
    const int nIdx0 = pRig->undoIndex();
    const int nDone0 = pRig->nTrainDone;
    expect(openExtras(pRig) && clickName(pRig, "tplStdShape"), "standard shape clicked");
    expect(waitTrained(pRig, nDone0), "trained");
    expect(!pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty(), "fixture: the shape template is trained");
    const int nAfter = pRig->undoIndex();
    // 20261112 ZJH 修 B：标准形状（合成图 + 框 + 训练）是一整步，撤一次就回到做之前、不留带标记的草稿
    expect(nAfter == nIdx0 + 1, "fixture: the standard shape is one step", QString::number(nAfter - nIdx0));
    expect(undoDownTo(pRig, nIdx0, 1) == 1, "the standard shape was undone in one step");
    expect(!pRig->pCtl->draft().dirty(), "and no marked draft is left behind");
    pRig->pCtl->setImageSource(TplImageSource::Current);   // 20261112 ZJH 调机图（十字）当训练图：现在是普通图，不是合成图
    pRig->settle();
    expect(pRig->pCtl->imageSource() == TplImageSource::Current, "fixture: the picture is the setup image now");
    dragRoi(pRig, pRig->roiShape);   // 20261112 ZJH 在调机图上新拖一个框
    expect(pRig->pCtl->draft().bRoi, "fixture: the new box is in the draft");
    expect(trainByClick(pRig), "suggestion 1: training the new box on the setup image is not refused by a left-over standard-shape mark");
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxgenundo：已训练 v2 的甲，「标准形状…」训成 v3 → 顶栏撤销一次整步回去（线上回 v2、草稿干净、图来源正常）→ 重做一次回 v3、草稿干净；「装模板包…」同测一遍
// 20261112 ZJH 用户走查现象 B：原来撤销栈压了「框模板」+「训练」两步，撤一次只撤训练，草稿里留着合成图坐标的模型框（带 bFromGenerated），页面写「已改，还没训练」
int genUndoCheck(TpxRig* pRig, const char* szTag, const std::function<void()>& fnDo) {
    const QString strTag = QString::fromLatin1(szTag);   // 20261112 ZJH 断言文案里带上是哪条路
    const TemplateEntry* pE = pRig->pCtl->current();      // 20261112 ZJH 选中的条目
    const QString strKey = pE ? pE->key() : QString();    // 20261112 ZJH 条目键
    const QString strRefBefore = pRig->param(QStringLiteral("甲"), QStringLiteral("refImage"));   // 20261112 ZJH 做之前线上的参考图
    const QVariantMap roiBefore = pRig->paramMap(QStringLiteral("甲"), QStringLiteral("modelRoi"));   // 20261112 ZJH 做之前线上的模型框
    const int nVerBefore = pRig->pCtl->onlineVersion();   // 20261112 ZJH 做之前的线上版本号
    const int nIdx0 = pRig->undoIndex();                  // 20261112 ZJH 做之前撤销栈位置
    expect(nVerBefore >= 2, "fixture: the node is trained (v2 or later) before the operation", strTag + QString::number(nVerBefore));
    fnDo();   // 20261112 ZJH 做：标准形状 / 装包（里面自己等训练结束）
    const QString strRefNew = pRig->param(QStringLiteral("甲"), QStringLiteral("refImage"));   // 20261112 ZJH 训练生效后的参考图
    const QVariantMap roiNew = pRig->paramMap(QStringLiteral("甲"), QStringLiteral("modelRoi"));   // 20261112 ZJH 训练生效后的模型框
    expect(pRig->pCtl->onlineVersion() == nVerBefore + 1 && strRefNew != strRefBefore, "the operation trained a new version", strTag + QStringLiteral(" v") + QString::number(pRig->pCtl->onlineVersion()));
    expect(!pRig->pCtl->draft().dirty(), "after the training the draft is consumed", strTag);
    expect(pRig->undoIndex() == nIdx0 + 1, "picture + box + training are one undo step", strTag + QStringLiteral(" ") + QString::number(pRig->undoIndex() - nIdx0));
    // ---- 撤销一次 ----
    QString strWhy;   // 20261112 ZJH 撤不动的原因
    expect(pRig->pUndo->undo(&strWhy), "one undo works", strTag + QLatin1Char(' ') + strWhy);
    pRig->settle();
    expect(pRig->undoIndex() == nIdx0, "one undo is enough to be back before the operation", strTag + QStringLiteral(" ") + QString::number(pRig->undoIndex() - nIdx0));
    expect(pRig->param(QStringLiteral("甲"), QStringLiteral("refImage")) == strRefBefore && pRig->paramMap(QStringLiteral("甲"), QStringLiteral("modelRoi")) == roiBefore,
           "undo puts the online reference image and model box back", strTag);
    expect(pRig->pCtl->onlineVersion() == nVerBefore, "undo puts the online version back", strTag + QStringLiteral(" v") + QString::number(pRig->pCtl->onlineVersion()));
    expect(!pRig->pCtl->draft().dirty() && !pRig->pCtl->draft().bFromGenerated, "undo leaves a clean draft (no generated-picture box)", strTag);
    expect(pRig->pCtl->displayRoi() == roiBefore, "the drawn box is the online model box", strTag);
    expect(pRig->pCtl->imageSource() != TplImageSource::Generated, "the picture source is normal again", strTag);
    expect(pRig->pCtl->pillOf(strKey) == QStringLiteral("v%1").arg(nVerBefore), "the list says the old version, not 'changed, not trained'", strTag + QLatin1Char(' ') + pRig->pCtl->pillOf(strKey));
    // ---- 重做一次 ----
    expect(pRig->pUndo->redo(&strWhy), "one redo works", strTag + QLatin1Char(' ') + strWhy);
    pRig->settle();
    expect(pRig->param(QStringLiteral("甲"), QStringLiteral("refImage")) == strRefNew && pRig->paramMap(QStringLiteral("甲"), QStringLiteral("modelRoi")) == roiNew,
           "redo puts the new model back", strTag);
    expect(pRig->pCtl->onlineVersion() == nVerBefore + 1, "redo goes to the new version", strTag + QStringLiteral(" v") + QString::number(pRig->pCtl->onlineVersion()));
    expect(!pRig->pCtl->draft().dirty(), "redo leaves a clean draft", strTag);
    expect(pRig->pCtl->displayRoi() == roiNew, "and the drawn box is the new online box", strTag);
    return 0;   // 20261112 ZJH 断言都已记进 g_nFails
}

int scenarioGenUndo(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strBundle = strRoot + QStringLiteral("/bundle_circle");   // 20261112 ZJH 丙（圆）存成的包
    expect(exportVia(pRig, QStringLiteral("丙"), QString(), strBundle), "fixture: the circle bundle is made");
    expect(pRig->selectEntry(QStringLiteral("甲")), "node 甲 selected");
    // 20261112 ZJH 先把甲训成 v2（手拖框再训：第一次经页面训练 = 先登记原有那份 v1、再生效 v2）
    dragRoi(pRig, shrunkRoi(pRig->roiShape, 4.0));
    expect(trainByClick(pRig), "fixture: 甲 trained (v2)");
    expect(pRig->pCtl->onlineVersion() == 2, "fixture: 甲 is at v2", QString::number(pRig->pCtl->onlineVersion()));
    pRig->pCtl->setImageSource(TplImageSource::Train);   // 20261112 ZJH 眼前看训练图（撤销后「图来源正常」就是它）
    pRig->settle();
    // ---- 标准形状 ----
    pRig->pPage->setStandardShapeAsker([](StandardShapeSpec* pSpec) { pSpec->strKind = QStringLiteral("circle"); pSpec->dSize = 100.0; return true; });
    genUndoCheck(pRig, "stdshape", [pRig] {
        const int nDone = pRig->nTrainDone;   // 20261112 ZJH 点之前训练结束了几次
        expect(openExtras(pRig) && clickName(pRig, "tplStdShape"), "standard shape clicked");
        expect(waitTrained(pRig, nDone), "standard shape trained");
    });
    // ---- 装模板包（上面一轮重做后甲在 v3，再装一次成 v4）----
    pRig->pCtl->setImageSource(TplImageSource::Train);
    pRig->settle();
    genUndoCheck(pRig, "bundle", [pRig, strBundle] {
        const int nDone = pRig->nTrainDone;
        expect(importVia(pRig, strBundle), "bundle import clicked");
        expect(waitTrained(pRig, nDone), "bundle trained");
    });
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 20261112 ZJH P1b：「标准形状」「装模板包」的撤销登记改成延迟登记（起草稿 / 放框当时不压步；训练生效只压训练这一步；没生效当场补压一条草稿步）——
// 评审 B1（按地址认命令会撤掉别人的步）/ B2（失败后再做一次，撤销放回上一份合成图草稿）/ I2（栈满后收栈失效）/ I3（退回路径丢手拖框草稿）的序列
// ============================================================================
// 20261112 ZJH 公共：甲训成 v2（手拖框再训：第一次经页面训练 = 先登记原有那份 v1、再生效 v2），眼前看训练图
bool prepareV2(TpxRig* pRig) {
    if (!pRig->selectEntry(QStringLiteral("甲"))) return false;
    dragRoi(pRig, shrunkRoi(pRig->roiShape, 4.0));
    if (!trainByClick(pRig)) return false;
    if (pRig->pCtl->onlineVersion() != 2) return false;
    pRig->pCtl->setImageSource(TplImageSource::Train);
    pRig->settle();
    return true;
}
// 20261112 ZJH 公共：标准形状的取参数小对话框缺省选「圆 100」
void setCircleAsker(TpxRig* pRig) {
    pRig->pPage->setStandardShapeAsker([](StandardShapeSpec* pSpec) { pSpec->strKind = QStringLiteral("circle"); pSpec->dSize = 100.0; return true; });
}
// 20261112 ZJH 公共：训练刚开（候选还在写）就点停止——造「训练没生效」，等草稿步补压完
void stopTrainNow(TpxRig* pRig) {
    pRig->pCtl->stop();
    pRig->settle();
}
// 20261112 ZJH 不变式 1：带合成图标记的脏草稿只能和它那张合成图同时出现（来源是合成 / 装入图）
bool genDraftConsistent(TpxRig* pRig) {
    const TemplateDraft& d = pRig->pCtl->draft();
    return !(d.dirty() && d.bFromGenerated) || pRig->pCtl->imageSource() == TplImageSource::Generated;
}

// 场景 tpxgenseqa：评审 B1 序列甲——标准形状训练没生效 → 撤销 → 拖框 D1 → 撤销 D1 → 拖框 D3 → 训练生效 → 撤销训练：别的步一步没丢；
// 20261112 ZJH P1c R2：D1 / D3 是在合成图上拖的、坐标在合成图的坐标系里，带「按合成图做的」标记——撤销训练后眼前是训练图，D3 不放回（改前：D3 放回训练图上）
int scenarioGenSeqA(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(prepareV2(pRig), "fixture: 甲 at v2");
    setCircleAsker(pRig);
    const QString strRefV2 = pRig->param(QStringLiteral("甲"), QStringLiteral("refImage"));
    const int nIdx0 = pRig->undoIndex();
    expect(openExtras(pRig) && clickName(pRig, "tplStdShape"), "standard shape clicked");
    stopTrainNow(pRig);   // 20261112 ZJH 训练没生效：草稿步补压成一步
    expect(pRig->pCtl->onlineVersion() == 2, "the stopped training changed nothing online");
    expect(pRig->pCtl->draft().dirty() && pRig->pCtl->draft().bFromGenerated && pRig->pCtl->imageSource() == TplImageSource::Generated, "the draft is the generated one on the generated picture");
    expect(pRig->undoIndex() == nIdx0 + 1, "a failed standard shape leaves exactly one (draft) step", QString::number(pRig->undoIndex() - nIdx0));
    QString strWhy;
    expect(pRig->pUndo->undo(&strWhy), "undo that step", strWhy);
    pRig->settle();
    expect(!pRig->pCtl->draft().dirty(), "undoing it takes the generated draft away");
    expect(genDraftConsistent(pRig), "no generated draft on another picture after the undo");
    const QVariantMap roiD1 = shrunkRoi(pRig->roiCircle, 6.0);   // 20261112 ZJH 第一次手拖
    const QVariantMap roiD3 = shrunkRoi(pRig->roiCircle, 3.0);   // 20261112 ZJH 第二次手拖（要训的）
    dragRoi(pRig, roiD1);
    expect(pRig->pUndo->undo(&strWhy), "undo the first drag", strWhy);
    pRig->settle();
    dragRoi(pRig, roiD3);
    expect(pRig->pCtl->draft().bRoi && pRig->pCtl->draft().roi == roiD3 && pRig->pCtl->draft().bFromGenerated, "the hand-dragged box D3 is in the draft, marked as made on the generated picture (P1c R2)");
    const int nIdx2 = pRig->undoIndex();
    expect(nIdx2 == nIdx0 + 1, "the stack holds only the D3 step above the start", QString::number(nIdx2 - nIdx0));
    expect(trainByClick(pRig), "training D3 on the generated circle picture passes");
    expect(pRig->pCtl->onlineVersion() == 3, "now at v3", QString::number(pRig->pCtl->onlineVersion()));
    expect(pRig->undoIndex() == nIdx2 + 1, "the training is one step above the D3 step (nothing was swallowed or removed)", QString::number(pRig->undoIndex() - nIdx2));
    expect(pRig->pUndo->undo(&strWhy), "undo the training", strWhy);
    pRig->settle();
    expect(pRig->param(QStringLiteral("甲"), QStringLiteral("refImage")) == strRefV2 && pRig->pCtl->onlineVersion() == 2, "online is back at v2");
    expect(!pRig->pCtl->draft().dirty(), "P1c R2: D3 was made on the generated picture, its coordinates do not belong to the training picture now on screen: it is not put back");
    expect(genDraftConsistent(pRig), "no generated draft on another picture");
    expect(pRig->undoIndex() == nIdx2, "and the D3 step is still on the stack", QString::number(pRig->undoIndex() - nIdx2));
    expect(pRig->pUndo->redo(&strWhy), "redo the training", strWhy);
    pRig->settle();
    expect(pRig->pCtl->onlineVersion() == 3 && !pRig->pCtl->draft().dirty(), "redo: v3 again, clean draft");
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxgenseqc：评审 R4 序列 c——标准形状没过补压 S → 在合成图上拖框 D → 训练通过 T → 撤 T（回 v2、草稿空、眼前是训练图）→ 撤 D → 撤 S → 重做 S → 重做 D → 重做 T。
// 撤 D / 重做 S / 重做 D：这几步的草稿是合成图坐标系里的，眼前是训练图，放不回——但步照样「做成」，不能无声空撤：带告警说清楚；栈一步不丢、线上版本对
int scenarioGenSeqC(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(prepareV2(pRig), "fixture: 甲 at v2");
    setCircleAsker(pRig);
    const QString strRefV2 = pRig->param(QStringLiteral("甲"), QStringLiteral("refImage"));
    const int nIdx0 = pRig->undoIndex();
    expect(openExtras(pRig) && clickName(pRig, "tplStdShape"), "standard shape clicked");
    stopTrainNow(pRig);   // 20261112 ZJH 训练没生效：补压草稿步 S
    expect(pRig->undoIndex() == nIdx0 + 1 && pRig->pCtl->draft().dirty() && pRig->pCtl->draft().bFromGenerated, "S: one draft step, the generated draft stays", QString::number(pRig->undoIndex() - nIdx0));
    const QVariantMap roiD = shrunkRoi(pRig->roiCircle, 3.0);   // 20261112 ZJH 在合成图上拖的框 D（要训的）
    dragRoi(pRig, roiD);
    expect(pRig->pCtl->draft().roi == roiD && pRig->pCtl->draft().bFromGenerated, "D: the dragged box is in the draft, marked as made on the generated picture");
    expect(pRig->undoIndex() == nIdx0 + 2, "D is one more step", QString::number(pRig->undoIndex() - nIdx0));
    expect(trainByClick(pRig), "T: training D on the generated picture passes");
    expect(pRig->pCtl->onlineVersion() == 3 && pRig->undoIndex() == nIdx0 + 3, "now at v3, T is the third step", QString::number(pRig->undoIndex() - nIdx0));
    QString strWhy;
    // ---- 撤 T：回 v2，草稿空 ----
    expect(pRig->pUndo->undo(&strWhy), "undo T", strWhy);
    pRig->settle();
    expect(pRig->pCtl->onlineVersion() == 2 && pRig->param(QStringLiteral("甲"), QStringLiteral("refImage")) == strRefV2 && !pRig->pCtl->draft().dirty(), "undo T: v2, empty draft");
    expect(pRig->pCtl->imageSource() != TplImageSource::Generated, "the picture on screen is not the generated one now");
    // ---- 撤 D：放不回、带告警 ----
    strWhy.clear();
    expect(pRig->pUndo->undo(&strWhy), "undo D (the step is done, with a warning)", strWhy);
    pRig->settle();
    expect(strWhy.contains(QStringLiteral("没有可放回的内容")), "R4: undoing D says nothing could be put back", strWhy);
    expect(!pRig->pCtl->draft().dirty() && genDraftConsistent(pRig), "and no draft appears on the training picture");
    // ---- 撤 S：回到做标准形状之前（没有草稿）——合法的还原，不是放不回 ----
    strWhy.clear();
    expect(pRig->pUndo->undo(&strWhy), "undo S", strWhy);
    pRig->settle();
    expect(pRig->undoIndex() == nIdx0 && !pRig->pCtl->draft().dirty(), "undo S: back at the start, empty draft", QString::number(pRig->undoIndex() - nIdx0));
    // ---- 重做 S、D、T：S / D 的草稿在合成图坐标系里，眼前是训练图：都放不回、都带告警；T 回 v3 ----
    strWhy.clear();
    expect(pRig->pUndo->redo(&strWhy), "redo S", strWhy);
    pRig->settle();
    expect(strWhy.contains(QStringLiteral("没有可放回的内容")), "R4: redoing S says nothing could be put back", strWhy);
    strWhy.clear();
    expect(pRig->pUndo->redo(&strWhy), "redo D", strWhy);
    pRig->settle();
    expect(strWhy.contains(QStringLiteral("没有可放回的内容")), "R4: redoing D says nothing could be put back", strWhy);
    expect(!pRig->pCtl->draft().dirty() && genDraftConsistent(pRig), "still no generated draft on the training picture");
    strWhy.clear();
    expect(pRig->pUndo->redo(&strWhy), "redo T", strWhy);
    pRig->settle();
    expect(pRig->pCtl->onlineVersion() == 3 && !pRig->pCtl->draft().dirty() && pRig->undoIndex() == nIdx0 + 3, "redo T: v3 again, clean draft, all three steps are on the stack", QString::number(pRig->undoIndex() - nIdx0));
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxgenseqb2：评审 B2——装包训练没过（草稿 G1）→ 换标准形状做 ② → ② 生效 → 撤销：线上回 v2、草稿干净（不放回 G1：它的坐标系是别的图）
int scenarioGenSeqB2(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strGood = strRoot + QStringLiteral("/bundle_good");
    expect(exportVia(pRig, QStringLiteral("甲"), QString(), strGood), "good bundle made");
    expect(craftBundle(strGood, strRoot + QStringLiteral("/bundle_gray"), [](QJsonObject*) {}), "fixture: gray bundle");
    {
        HalconCpp::HImage hoGray;
        hoGray.GenImageConst("byte", 360, 480);
        hoGray.WriteImage("png", 0, (strRoot + QStringLiteral("/bundle_gray/ref.png")).toStdString().c_str());
    }
    expect(prepareV2(pRig), "fixture: 甲 at v2");
    const QString strRefV2 = pRig->param(QStringLiteral("甲"), QStringLiteral("refImage"));
    const QVariantMap roiV2 = pRig->paramMap(QStringLiteral("甲"), QStringLiteral("modelRoi"));
    const QString strKey = pRig->pCtl->current() ? pRig->pCtl->current()->key() : QString();
    const int nIdx0 = pRig->undoIndex();
    int nDone = pRig->nTrainDone;
    expect(importVia(pRig, strRoot + QStringLiteral("/bundle_gray")), "the gray bundle imported (the training will fail)");
    expect(waitTrained(pRig, nDone), "the failed training ended");
    expect(pRig->pCtl->onlineVersion() == 2 && pRig->pCtl->draft().dirty() && pRig->pCtl->draft().bFromGenerated, "fixture: nothing went online, the bundle draft is still there");
    expect(pRig->undoIndex() == nIdx0 + 1, "the failed import is one draft step", QString::number(pRig->undoIndex() - nIdx0));
    setCircleAsker(pRig);
    nDone = pRig->nTrainDone;
    expect(openExtras(pRig) && clickName(pRig, "tplStdShape"), "standard shape clicked");
    expect(waitTrained(pRig, nDone), "standard shape trained");
    expect(pRig->pCtl->onlineVersion() == 3, "now at v3", QString::number(pRig->pCtl->onlineVersion()));
    expect(pRig->undoIndex() == nIdx0 + 2, "the success is one training step on top of the failed import's draft step", QString::number(pRig->undoIndex() - nIdx0));
    QString strWhy;
    expect(pRig->pUndo->undo(&strWhy), "undo the training", strWhy);
    pRig->settle();
    expect(pRig->param(QStringLiteral("甲"), QStringLiteral("refImage")) == strRefV2 && pRig->pCtl->onlineVersion() == 2, "online is back at v2");
    expect(!pRig->pCtl->draft().dirty(), "B2: the earlier bundle's draft (generated coordinates) is not put back on the training picture");
    expect(pRig->pCtl->displayRoi() == roiV2, "the drawn box is the online model box");
    expect(pRig->pCtl->pillOf(strKey) == QStringLiteral("v2"), "the list says v2, not 'changed, not trained'", pRig->pCtl->pillOf(strKey));
    expect(genDraftConsistent(pRig), "no generated draft on another picture");
    expect(pRig->pUndo->redo(&strWhy), "redo the training", strWhy);
    pRig->settle();
    expect(pRig->pCtl->onlineVersion() == 3 && !pRig->pCtl->draft().dirty() && genDraftConsistent(pRig), "redo: v3 again, clean draft");
    // 20261112 ZJH 再往下撤：补压的那条草稿步（装包失败）——撤销放回装包之前（没有草稿），重做时那份合成图草稿已对不上眼前的图，不放回
    expect(pRig->pUndo->undo(&strWhy), "undo the training again", strWhy);
    pRig->settle();
    expect(pRig->pUndo->undo(&strWhy), "undo the failed import's draft step", strWhy);
    pRig->settle();
    expect(!pRig->pCtl->draft().dirty() && genDraftConsistent(pRig), "that undo leaves a clean draft", pRig->pCtl->draft().dirty() ? QStringLiteral("dirty") : QString());
    strWhy.clear();
    expect(pRig->pUndo->redo(&strWhy), "redo the failed import's draft step", strWhy);
    pRig->settle();
    expect(genDraftConsistent(pRig), "B2: redoing it never leaves a generated draft on the training picture", QStringLiteral("source %1").arg(static_cast<int>(pRig->pCtl->imageSource())));
    expect(strWhy.contains(QStringLiteral("没有可放回的内容")), "P1c R4: and the step says nothing could be put back instead of silently doing nothing", strWhy);
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxgenseqi3：评审 I3——手拖框 + 掩模 B0 → 装包训练没生效 → 撤销装包步（B0 回来，来源仍是包图）→ 训练通过 → 撤销训练：B0 照旧放回
int scenarioGenSeqI3(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strBundle = strRoot + QStringLiteral("/bundle_circle");
    expect(exportVia(pRig, QStringLiteral("丙"), QString(), strBundle), "circle bundle made");
    expect(prepareV2(pRig), "fixture: 甲 at v2");
    const QVariantMap roiB0 = shrunkRoi(pRig->roiCircle, 4.0);   // 20261112 ZJH 用户手拖的框（在圆形包图的坐标上训得过）
    dragRoi(pRig, roiB0);
    HalconCpp::HRegion hoMask, hoNone;
    hoMask.GenRectangle1(170.0, 230.0, 190.0, 250.0);
    hoNone.GenEmptyRegion();
    pRig->pCtl->setMaskLayers(hoMask, hoNone, QStringLiteral("test mask"));
    pRig->settle();
    expect(pRig->pCtl->draft().bRoi && pRig->pCtl->draft().bMask, "fixture: the user's box and mask B0 are in the draft");
    const int nIdxB0 = pRig->undoIndex();
    expect(importVia(pRig, strBundle), "the circle bundle imported");
    stopTrainNow(pRig);   // 20261112 ZJH 训练没生效：装包那一步补压成草稿步
    expect(pRig->pCtl->onlineVersion() == 2 && pRig->pCtl->imageSource() == TplImageSource::Generated, "fixture: nothing went online, the picture is the bundle's");
    expect(pRig->undoIndex() == nIdxB0 + 1, "the failed import is one draft step", QString::number(pRig->undoIndex() - nIdxB0));
    QString strWhy;
    expect(pRig->pUndo->undo(&strWhy), "undo the import step", strWhy);
    pRig->settle();
    expect(pRig->pCtl->draft().bRoi && pRig->pCtl->draft().roi == roiB0 && pRig->pCtl->draft().bMask && !pRig->pCtl->draft().bFromGenerated, "B0 is back (box and mask), the picture is still the bundle's");
    expect(trainByClick(pRig), "training B0 on the bundle picture passes");
    expect(pRig->pCtl->onlineVersion() == 3, "now at v3", QString::number(pRig->pCtl->onlineVersion()));
    expect(pRig->pUndo->undo(&strWhy), "undo the training", strWhy);
    pRig->settle();
    expect(pRig->pCtl->onlineVersion() == 2, "online is back at v2");
    expect(pRig->pCtl->draft().bRoi && pRig->pCtl->draft().roi == roiB0 && pRig->pCtl->draft().bMask && !pRig->pCtl->draft().bFromGenerated, "I3: the user's hand-dragged box and mask B0 are put back as before");
    expect(genDraftConsistent(pRig), "no generated draft on another picture");
    expect(pRig->pUndo->redo(&strWhy), "redo the training", strWhy);
    pRig->settle();
    expect(pRig->pCtl->onlineVersion() == 3 && !pRig->pCtl->draft().dirty(), "redo: v3, clean draft");
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxgenfull：评审 I2——撤销栈满（上限 200）后标准形状生效：撤销一次整步回去、重做一次回来（收栈不靠栈下标）
int scenarioGenFull(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(prepareV2(pRig), "fixture: 甲 at v2");
    const QVariantMap roiV2 = pRig->paramMap(QStringLiteral("甲"), QStringLiteral("modelRoi"));
    for (int i = 0; i < 205; ++i) {   // 20261112 ZJH 把栈填满：超过上限的最老几条被挤掉
        pRig->pUndo->recordNeutralAction(QStringLiteral("填充"), [](QString*) { return true; }, [](QString*) { return true; });
    }
    expect(pRig->pUndo->stack()->count() == 200, "fixture: the undo stack is full", QString::number(pRig->pUndo->stack()->count()));
    setCircleAsker(pRig);
    const int nDone = pRig->nTrainDone;
    expect(openExtras(pRig) && clickName(pRig, "tplStdShape"), "standard shape clicked");
    expect(waitTrained(pRig, nDone), "standard shape trained");
    expect(pRig->pCtl->onlineVersion() == 3, "now at v3");
    QString strWhy;
    expect(pRig->pUndo->undo(&strWhy), "one undo", strWhy);
    pRig->settle();
    expect(pRig->pCtl->onlineVersion() == 2 && pRig->paramMap(QStringLiteral("甲"), QStringLiteral("modelRoi")) == roiV2, "I2: one undo puts v2 back on a full stack");
    expect(!pRig->pCtl->draft().dirty() && genDraftConsistent(pRig), "and the draft is clean");
    expect(pRig->pUndo->undoText() == QStringLiteral("填充"), "and the next undo step is the older one (the standard shape was one step)", pRig->pUndo->undoText());
    expect(pRig->pUndo->redo(&strWhy), "one redo", strWhy);
    pRig->settle();
    expect(pRig->pCtl->onlineVersion() == 3 && !pRig->pCtl->draft().dirty() && !pRig->pUndo->canRedo(), "I2: one redo brings v3 back with a clean draft");
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxgenconsist：不变式 1——失败后补压的草稿步被撤销再重做时，眼前不是那张合成图就不放回合成图坐标的草稿；还是那张图就照放
int scenarioGenConsist(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(prepareV2(pRig), "fixture: 甲 at v2");
    setCircleAsker(pRig);
    expect(openExtras(pRig) && clickName(pRig, "tplStdShape"), "standard shape clicked");
    stopTrainNow(pRig);
    expect(pRig->pCtl->draft().dirty() && pRig->pCtl->draft().bFromGenerated && pRig->pCtl->imageSource() == TplImageSource::Generated, "fixture: the failed standard shape left its draft on its picture");
    QString strWhy;
    expect(pRig->pUndo->undo(&strWhy), "undo the draft step", strWhy);
    pRig->settle();
    expect(!pRig->pCtl->draft().dirty(), "the draft is gone");
    // 20261112 ZJH 还是那张合成图：重做照放（正向对照）
    expect(pRig->pUndo->redo(&strWhy), "redo while the picture is still the generated one", strWhy);
    pRig->settle();
    expect(pRig->pCtl->draft().dirty() && pRig->pCtl->draft().bFromGenerated && pRig->pCtl->imageSource() == TplImageSource::Generated, "redo puts the generated draft back while its picture is on screen");
    // 20261112 ZJH 切回训练图再撤销 / 重做：草稿不能带着合成图坐标出现在训练图上
    expect(pRig->pUndo->undo(&strWhy), "undo again", strWhy);
    pRig->settle();
    pRig->pCtl->setImageSource(TplImageSource::Train);
    pRig->settle();
    expect(pRig->pCtl->imageSource() == TplImageSource::Train, "the picture is the training image now");
    strWhy.clear();
    expect(pRig->pUndo->redo(&strWhy), "redo after switching the picture", strWhy);
    pRig->settle();
    expect(strWhy.contains(QStringLiteral("没有可放回的内容")), "P1c R4: the redo that could not put the draft back says so", strWhy);
    expect(genDraftConsistent(pRig), "redo never puts generated-picture coordinates onto the training image", QStringLiteral("dirty=%1 gen=%2").arg(pRig->pCtl->draft().dirty()).arg(pRig->pCtl->draft().bFromGenerated));
    expect(!pRig->pCtl->draft().dirty(), "it leaves a clean draft instead");
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxstaleretrain：带「来自模板包」标记的草稿、眼前的图不是包图——改了马上重训不排防抖（不许每一跳弹一次拒绝）（评审建议 1）
int scenarioStaleRetrain(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strGood = strRoot + QStringLiteral("/bundle_good");
    expect(exportVia(pRig, QStringLiteral("甲"), QString(), strGood), "good bundle made");
    expect(craftBundle(strGood, strRoot + QStringLiteral("/bundle_gray"), [](QJsonObject*) {}), "fixture: gray bundle");
    {
        HalconCpp::HImage hoGray;
        hoGray.GenImageConst("byte", 360, 480);
        hoGray.WriteImage("png", 0, (strRoot + QStringLiteral("/bundle_gray/ref.png")).toStdString().c_str());
    }
    expect(pRig->selectEntry(QStringLiteral("乙")), "node 乙 selected");
    const int nDone = pRig->nTrainDone;
    expect(importVia(pRig, strRoot + QStringLiteral("/bundle_gray")), "the gray bundle imported (the training will fail)");
    pRig->settle();
    expect(pRig->nTrainDone > nDone && pRig->pCtl->draft().dirty(), "fixture: the bundle's draft is still there");
    expect(pRig->selectEntry(QStringLiteral("甲")) && pRig->selectEntry(QStringLiteral("乙")), "switched away and back");
    expect(pRig->pCtl->imageSource() != TplImageSource::Generated, "fixture: the picture is not the bundle's any more");
    pRig->pCtl->setLiveRetrain(true);
    pRig->pCtl->setDraftModelParam(QStringLiteral("numLevels"), 5);
    expect(!pRig->pCtl->retrainScheduled(), "suggestion 1: no debounce retrain is armed for a draft that can not be trained on this picture");
    pump(TemplatePageController::kRetrainDebounceMs + 500);
    expect(!pRig->pPage->hintShown().contains(QStringLiteral("模板包 / 标准形状")), "suggestion 1: and no refusal popped up on its own", pRig->pPage->hintShown());
    pRig->pCtl->setLiveRetrain(false);
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxstdshapefresh：装带掩模 / 原点的包（训练没成、草稿还在）后做标准形状——标准形状起一份新草稿，不带包的掩模 / 原点（评审建议 2）
int scenarioStdShapeFresh(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    const QString strMasked = strRoot + QStringLiteral("/bundle_masked");
    expect(pRig->selectEntry(QStringLiteral("甲")), "node 甲 selected");
    HalconCpp::HRegion hoMask;
    hoMask.GenRectangle1(170.0, 230.0, 190.0, 250.0);
    HalconCpp::HRegion hoNone;
    hoNone.GenEmptyRegion();
    pRig->pCtl->setMaskLayers(hoMask, hoNone, QStringLiteral("test mask"));
    expect(trainByClick(pRig), "甲 trained with a mask");
    expect(exportVia(pRig, QStringLiteral("甲"), QString(), strMasked), "bundle with a mask made");
    expect(craftBundle(strMasked, strRoot + QStringLiteral("/bundle_gray"), [](QJsonObject* o) {
               QJsonObject oParams = o->value(QStringLiteral("params")).toObject();
               oParams.insert(QStringLiteral("originRow"), 7.0);
               oParams.insert(QStringLiteral("originCol"), -5.0);
               o->insert(QStringLiteral("params"), oParams);
           }),
           "fixture: bundle with a mask and a locating point");
    {
        HalconCpp::HImage hoGray;
        hoGray.GenImageConst("byte", 360, 480);
        hoGray.WriteImage("png", 0, (strRoot + QStringLiteral("/bundle_gray/ref.png")).toStdString().c_str());
    }
    expect(pRig->selectEntry(QStringLiteral("乙")), "node 乙 selected");
    int nDone = pRig->nTrainDone;
    expect(importVia(pRig, strRoot + QStringLiteral("/bundle_gray")), "the bundle imported (the training will fail on the gray picture)");
    pRig->settle();
    expect(pRig->nTrainDone > nDone && pRig->pCtl->draft().bMask && pRig->pCtl->draft().bOrigin, "fixture: the bundle's mask and locating point are still in the draft");
    pRig->pPage->setStandardShapeAsker([](StandardShapeSpec* pSpec) { pSpec->strKind = QStringLiteral("circle"); pSpec->dSize = 100.0; return true; });
    nDone = pRig->nTrainDone;
    expect(openExtras(pRig) && clickName(pRig, "tplStdShape"), "standard shape clicked");
    expect(waitTrained(pRig, nDone), "trained");
    expect(!pRig->param(QStringLiteral("乙"), QStringLiteral("refImage")).isEmpty(), "fixture: the shape template is trained");
    expect(pRig->param(QStringLiteral("乙"), QStringLiteral("maskFile")).isEmpty(), "suggestion 2: the bundle's mask was not trained into the standard-shape model");
    expect(std::abs(pRig->param(QStringLiteral("乙"), QStringLiteral("originRow")).toDouble()) < 1.0, "suggestion 2: nor the bundle's locating point", pRig->param(QStringLiteral("乙"), QStringLiteral("originRow")));
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxnamehide：名字框有真焦点、打了半截字，整个模板页被藏起——不许改名（评审：isVisible 守卫的存活变异）
int scenarioNameHide(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    QLineEdit* pEdit = pRig->pPage->findChild<QLineEdit*>(QStringLiteral("tplTplName"));
    expect(pEdit && shown(pRig, pEdit), "the name box is there");
    if (!pEdit) return 1;
    pRig->pPage->window()->activateWindow();
    pEdit->setFocus(Qt::OtherFocusReason);
    pump(150);
    expect(pEdit->hasFocus(), "the name box really has the focus");
    QKeyEvent typed(QEvent::KeyPress, Qt::Key_X, Qt::NoModifier, QStringLiteral("半"));   // 20261112 ZJH 打一个字，不回车
    QApplication::sendEvent(pEdit, &typed);
    expect(pEdit->text() != QStringLiteral("模板A"), "fixture: a half-typed name is in the box", pEdit->text());
    const int nIdx0 = pRig->undoIndex();
    pRig->pPage->hide();   // 20261112 ZJH 整个页被藏起（切页签 / 就地做切回工作区）：有焦点的名字框失焦
    pump(300);
    expect(tplNamesOf(pRig) == QStringList({QStringLiteral("模板A"), QStringLiteral("模板B")}) && pRig->undoIndex() == nIdx0, "hiding the whole page with a focused half-typed name renamed nothing", tplNamesOf(pRig).join(QLatin1Char(',')));
    // 20261112 ZJH 离屏下 hide 不一定真发 editingFinished：页面藏起之后再对名字框发一次它（模拟失焦信号迟到），守卫要挡住
    expect(!pEdit->isVisible(), "fixture: the name box is not visible now");
    emit pEdit->editingFinished();
    pump(300);
    expect(tplNamesOf(pRig) == QStringList({QStringLiteral("模板A"), QStringLiteral("模板B")}) && pRig->undoIndex() == nIdx0, "an editingFinished that arrives while the page is hidden renamed nothing (simulated)", tplNamesOf(pRig).join(QLatin1Char(',')));
    pRig->pPage->show();
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxcrossnode：单份节点叫「多#模板_X」、节点「多」里有模板「模板 X」——两个条目落在同一个版本文件上（节点名可以带 #）。
// 改名 → 训练另一个节点 → 撤销训练 → 撤销改名：目标位置上是活节点的清单，只靠 clearManifestSlot 的活条目检查拦住（评审：存活变异）
int scenarioCrossNode(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    {   // 20261112 ZJH 把单份节点「单」改名成「多#模板_X」（节点名规则只管空名 / 重名 / 与群组撞名，不拦 #）
        qv::StationDef& st = pRig->sol.stations[0];
        qv::FlowNode* pNode = st.flow.node(QStringLiteral("单"));
        expect(pNode != nullptr, "fixture: node 单");
        if (!pNode) return 1;
        pNode->strName = QStringLiteral("多#模板_X");
        for (qv::FlowEdge& e : st.flow.edges) {
            if (e.strTo == QStringLiteral("单")) e.strTo = QStringLiteral("多#模板_X");
        }
        pRig->pCtl->refresh();
    }
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    expect(renameByTyping(pRig, QStringLiteral("模板 X")), "A renamed to 'X' with a space (its version file is 多#模板_X.json)");
    expect(trainByClick(pRig), "trained (a manifest at 多#模板_X)");
    const int nIdxA = pRig->undoIndex();   // 20261112 ZJH 改名之前的栈位
    expect(renameByTyping(pRig, QStringLiteral("模板Y")), "renamed again (the manifest moves to 多#模板Y)");
    expect(pRig->selectEntry(QStringLiteral("多#模板_X")), "the single node 多#模板_X selected");
    dragRoi(pRig, pRig->roiShape);
    expect(trainByClick(pRig), "the single node trained (a live manifest now sits at 多#模板_X)");
    const QString strManifest = manifestPathOf(pRig, QStringLiteral("多#模板_X"));
    expect(QFile::exists(strManifest), "fixture: the single node's manifest is there");
    // ---- 撤销训练（及那一步框）到改名之后，再撤销改名：被拒 ----
    QString strWhy;
    undoDownTo(pRig, nIdxA + 1, 8);   // 20261112 ZJH 撤到「第二次改名」刚做完的栈位
    expect(pRig->undoIndex() == nIdxA + 1, "fixture: back right after the second rename", QStringLiteral("%1 vs %2").arg(pRig->undoIndex()).arg(nIdxA + 1));
    const bool bUndo = pRig->pUndo->undo(&strWhy);
    pRig->settle();
    expect(!bUndo, "undoing the rename is refused: the target place holds a live node's manifest", strWhy);
    expect(strWhy.contains(QStringLiteral("现有的模板")), "and the reason names the owner", strWhy);
    expect(tplNamesOf(pRig).contains(QStringLiteral("模板Y")), "the template is still named Y");
    expect(QFile::exists(strManifest) && manifestFiles(pRig->strRecipes, QStringLiteral("*orphan*")) == 0, "the live node's manifest was not set aside");
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxnameclick：名字框里打了新名字不回车，直接用真鼠标点别处——失焦 = 提交，改的是打字时对着的那一份（评审：失焦提交推迟一拍的回归担心）
int scenarioNameClick(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    QLineEdit* pEdit = pRig->pPage->findChild<QLineEdit*>(QStringLiteral("tplTplName"));
    expect(pEdit && shown(pRig, pEdit), "the name box is there");
    if (!pEdit) return 1;
    pRig->pPage->window()->activateWindow();
    pEdit->setFocus(Qt::OtherFocusReason);
    pump(150);
    expect(pEdit->hasFocus(), "the name box really has the focus");
    QTest::keyClicks(pEdit, QStringLiteral("Zed"));   // 20261112 ZJH 真键盘打字（不回车）
    expect(pEdit->text() == QStringLiteral("模板AZed"), "fixture: the new name is typed", pEdit->text());
    // ---- ① 真鼠标点清单里的另一份（模板B）：失焦当场提交，原来那份（模板A）被改名；选中换到模板B ----
    QTreeWidget* pTree = pRig->pPage->listWidget();
    QTreeWidgetItem* pItemB = nullptr;   // 20261112 ZJH 清单里模板B 那一行
    for (int g = 0; g < pTree->topLevelItemCount() && !pItemB; ++g) {
        for (int i = 0; i < pTree->topLevelItem(g)->childCount(); ++i) {
            if (pTree->topLevelItem(g)->child(i)->data(0, Qt::UserRole).toString() == QString::fromLatin1(kSt) + QStringLiteral("/多#模板B")) pItemB = pTree->topLevelItem(g)->child(i);
        }
    }
    expect(pItemB != nullptr && pTree->isVisible(), "fixture: B's row is in the list");
    if (!pItemB) return 1;
    const int nIdx0 = pRig->undoIndex();
    QTest::mouseClick(pTree->viewport(), Qt::LeftButton, Qt::NoModifier, pTree->visualItemRect(pItemB).center());
    pump(500);
    expect(pRig->pCtl->current() && pRig->pCtl->current()->strTemplate == QStringLiteral("模板B"), "fixture: the click selected B", pRig->pCtl->current() ? pRig->pCtl->current()->strTemplate : QString());
    expect(tplNamesOf(pRig) == QStringList({QStringLiteral("模板AZed"), QStringLiteral("模板B")}), "clicking another template commits the typed name onto the template it was typed for (A), not onto nothing", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(pRig->undoIndex() == nIdx0 + 1, "and the rename is one undo step", QStringLiteral("%1 -> %2").arg(nIdx0).arg(pRig->undoIndex()));
    QLineEdit* pEditB = pRig->pPage->findChild<QLineEdit*>(QStringLiteral("tplTplName"));
    expect(pEditB && pEditB->text() == QStringLiteral("模板B"), "the name box now shows B's name", pEditB ? pEditB->text() : QString());
    // ---- ② 在 B 的名字框里打字不回车，真点一颗会夺焦的按钮（搜索框工具）：同样提交，改的还是 B ----
    pEditB->setFocus(Qt::OtherFocusReason);
    pump(150);
    expect(pEditB->hasFocus(), "the name box has the focus again");
    QTest::keyClicks(pEditB, QStringLiteral("Q"));
    QPushButton* pSearch = pRig->pPage->toolButton(TplTool::Search);
    expect(pSearch && shown(pRig, pSearch) && pSearch->isEnabled(), "fixture: the search tool button is there");
    if (!pSearch) return 1;
    const int nIdx1 = pRig->undoIndex();
    QTest::mouseClick(pSearch, Qt::LeftButton, Qt::NoModifier, pSearch->rect().center());
    pump(500);
    expect(tplNamesOf(pRig) == QStringList({QStringLiteral("模板AZed"), QStringLiteral("模板BQ")}), "clicking a button commits the typed name onto B", tplNamesOf(pRig).join(QLatin1Char(',')));
    expect(pRig->undoIndex() == nIdx1 + 1, "and it is one undo step", QStringLiteral("%1 -> %2").arg(nIdx1).arg(pRig->undoIndex()));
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

// ============================================================================
// 20261112 ZJH 走查修复二 项 3 场景 tpxwheel：模板页右栏里的数值框 / 下拉 / 金字塔滑块没有键盘焦点时不吃滚轮（值不变、事件交回给外层滚动区）；有焦点时照常改值
// ============================================================================
// 20261112 ZJH 给控件送一个滚轮事件（直接 sendEvent，等价于 Qt 把滚轮派到这个控件上那一步）；交回控件有没有把它吃掉（accepted）
bool wheelAccepted(QWidget* pW) {
    const QPointF posLocal(pW->width() / 2.0, pW->height() / 2.0);   // 20261112 ZJH 控件中心（本地坐标）
    QWheelEvent ev(posLocal, pW->mapToGlobal(posLocal), QPoint(0, 0), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);   // 20261112 ZJH 向上滚一格
    ev.accept();   // 20261112 ZJH 与 Qt 派发前的缺省一致：先当吃掉，没焦点的控件要自己 ignore
    QApplication::sendEvent(pW, &ev);   // 20261112 ZJH 送给控件
    return ev.isAccepted();   // 20261112 ZJH 控件吃了没有
}

// 20261112 ZJH 数值框 / 下拉 / 滑块此刻的值（拼成字串好比）
QString wheelValueOf(QWidget* pW) {
    if (auto* pD = qobject_cast<QDoubleSpinBox*>(pW)) return QString::number(pD->value(), 'g', 12);   // 20261112 ZJH 小数框
    if (auto* pI = qobject_cast<QSpinBox*>(pW)) return QString::number(pI->value());                  // 20261112 ZJH 整数框
    if (auto* pC = qobject_cast<QComboBox*>(pW)) return QString::number(pC->currentIndex());          // 20261112 ZJH 下拉
    if (auto* pS = qobject_cast<QSlider*>(pW)) return QString::number(pS->value());                   // 20261112 ZJH 滑块
    return QString();   // 20261112 ZJH 别的控件不管
}

// 20261112 ZJH 没焦点的控件吃滚轮的情形：送一格滚轮，交回「吃了或值变了」
bool wheelEatenUnfocused(TpxRig* pRig, QWidget* pW) {
    pW->clearFocus();   // 20261112 ZJH 确保没有焦点
    pump(30);
    const QString strBefore = wheelValueOf(pW);   // 20261112 ZJH 送之前的值
    const bool bAccepted = wheelAccepted(pW);     // 20261112 ZJH 送一格滚轮
    pump(30);
    (void)pRig;
    return bAccepted || wheelValueOf(pW) != strBefore;   // 20261112 ZJH 吃了事件或改了值 = 没守住
}

int scenarioWheel(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("乙")), "blank node selected");
    pRig->pCtl->onRoiDrawn(pRig->roiShape);
    expect(trainByClick(pRig), "node trained (real backtest) so the level slider is on");
    expect(pRig->selectEntry(QStringLiteral("乙")), "node reselected");
    expect(openExtras(pRig), "extras expanded");
    pRig->pPage->activateWindow();   // 20261112 ZJH 窗口激活：焦点才算数
    pump(100);
    QScrollArea* pScroll = pRig->pPage->findChild<QScrollArea*>();   // 20261112 ZJH 右栏滚动区
    auto* pMin = qobject_cast<QDoubleSpinBox*>(pRig->pPage->liveEditor(QStringLiteral("minScore")));   // 20261112 ZJH 最低分数数值框
    QSlider* pSlider = pRig->pPage->findChild<QSlider*>(QStringLiteral("tplLevelSlider"));   // 20261112 ZJH 金字塔滑块
    expect(pScroll && pMin && pMin->isEnabled() && pSlider && pSlider->isEnabled(), "fixture: side scroll area, min score box and the level slider are there and on");
    if (!pScroll || !pMin || !pSlider) return 1;
    // ---- 最低分数数值框：没焦点不吃、不改；有焦点照常改 ----
    expect(!wheelEatenUnfocused(pRig, pMin), "3: the min score box without focus neither eats the wheel nor changes", wheelValueOf(pMin));
    pMin->setFocus(Qt::OtherFocusReason);
    pump(50);
    expect(pMin->hasFocus(), "fixture: the min score box got the focus");
    const QString strMinBefore = wheelValueOf(pMin);
    wheelAccepted(pMin);
    expect(wheelValueOf(pMin) != strMinBefore, "3: with the focus in it the wheel changes the value as usual", strMinBefore + QStringLiteral(" -> ") + wheelValueOf(pMin));
    pMin->clearFocus();
    // ---- 右栏里所有数值框 / 下拉 / 滑块：没焦点都不吃（含一个下拉）----
    int nChecked = 0, nCombo = 0, nSpin = 0;   // 20261112 ZJH 查了几个 / 其中下拉几个 / 数值框几个
    QWidget* pHost = pScroll->widget();   // 20261112 ZJH 右栏内容
    for (QWidget* pW : pHost->findChildren<QWidget*>()) {
        if (!(qobject_cast<QAbstractSpinBox*>(pW) || qobject_cast<QComboBox*>(pW) || qobject_cast<QSlider*>(pW))) continue;   // 20261112 ZJH 只看这三类
        if (!pW->isVisibleTo(pRig->pPage) || !pW->isEnabled()) continue;   // 20261112 ZJH 看不见 / 灰着的不会收到滚轮
        if (qobject_cast<QLineEdit*>(pW) || pW->objectName() == QLatin1String("qt_spinbox_lineedit")) continue;   // 20261112 ZJH 数值框里的行编辑不算
        ++nChecked;
        if (qobject_cast<QComboBox*>(pW)) ++nCombo;
        if (qobject_cast<QAbstractSpinBox*>(pW)) ++nSpin;
        expect(!wheelEatenUnfocused(pRig, pW), "3: every spin box / combo / slider in the side column ignores the wheel without focus", QString::fromLatin1(pW->metaObject()->className()) + QLatin1Char(' ') + pW->objectName() + QLatin1Char(' ') + wheelValueOf(pW));
    }
    expect(nChecked >= 3 && nCombo >= 1 && nSpin >= 1, "fixture: the sweep saw a spin box, a combo box and the slider", QStringLiteral("%1 total / %2 combo / %3 spin").arg(nChecked).arg(nCombo).arg(nSpin));
    // ---- 20261112 评审 I6：「高级」折叠里的编辑器（折叠时不可见，上面的扫描看不到它们）：展开后再扫一遍 ----
    QPushButton* pAdv = nullptr;   // 20261112 ZJH 「高级（N 项）」开关
    for (QPushButton* pB : pHost->findChildren<QPushButton*>()) if (pB->text().startsWith(QStringLiteral("高级"))) pAdv = pB;
    expect(pAdv != nullptr, "fixture: the advanced fold toggle is there");
    if (pAdv) {
        pAdv->click();   // 20261112 ZJH 展开
        pump(200);
        int nAdvChecked = 0;   // 20261112 ZJH 展开后新看到的编辑器个数
        for (QWidget* pW : pHost->findChildren<QWidget*>()) {
            if (!(qobject_cast<QAbstractSpinBox*>(pW) || qobject_cast<QComboBox*>(pW) || qobject_cast<QSlider*>(pW))) continue;
            if (!pW->isVisibleTo(pRig->pPage) || !pW->isEnabled() || pW->objectName() == QLatin1String("qt_spinbox_lineedit")) continue;
            if (qobject_cast<QLineEdit*>(pW)) continue;
            ++nAdvChecked;
            expect(!wheelEatenUnfocused(pRig, pW), "3: every editor inside the opened advanced fold ignores the wheel without focus too", QString::fromLatin1(pW->metaObject()->className()) + QLatin1Char(' ') + pW->objectName() + QLatin1Char(' ') + wheelValueOf(pW));
        }
        expect(nAdvChecked > nChecked, "fixture: expanding the advanced fold made more editors visible", QStringLiteral("%1 -> %2").arg(nChecked).arg(nAdvChecked));
    }
    // ---- 20261112 评审建议 8：中栏的下拉 / 数值框（模板下拉、定位框下拉、来源下拉、画笔数值框；不在右栏滚动区里，但鼠标路过滚轮会换模板 / 来源）：行为 + 结构（含藏着的）----
    QComboBox* pSource = pRig->pPage->sourceCombo();
    expect(pSource && !wheelEatenUnfocused(pRig, pSource), "3: the image source combo in the centre column ignores the wheel without focus", pSource ? wheelValueOf(pSource) : QString());
    int nStructural = 0;   // 20261112 ZJH 页里全部数值框 / 下拉 / 滑块个数（含藏着的）
    for (QWidget* pW : pRig->pPage->findChildren<QWidget*>()) {
        if (!(qobject_cast<QAbstractSpinBox*>(pW) || qobject_cast<QComboBox*>(pW) || qobject_cast<QSlider*>(pW))) continue;
        if (pW->objectName() == QLatin1String("qt_spinbox_lineedit") || qobject_cast<QLineEdit*>(pW)) continue;
        if (pRig->pPage->strip() && pRig->pPage->strip()->isAncestorOf(pW)) continue;   // 20261112 ZJH 预览条（图下的「看第几个」等）是图像区的部件，不在本条范围
        ++nStructural;
        QString strChain;   // 20261112 ZJH 失败时带上父链，好认是谁
        for (QWidget* pP = pW->parentWidget(); pP && pP != pRig->pPage; pP = pP->parentWidget()) strChain += QString::fromLatin1(pP->metaObject()->className()) + QLatin1Char('<');
        expect(pW->focusPolicy() == Qt::StrongFocus, "3: every spin box / combo / slider of the template page (hidden ones too) has the wheel guard's focus policy", QString::fromLatin1(pW->metaObject()->className()) + QLatin1Char(' ') + pW->objectName() + QLatin1Char(' ') + strChain);
    }
    expect(nStructural >= 8, "fixture: the structural sweep saw the editors of the whole page", QString::number(nStructural));
    // ---- 金字塔滑块：有焦点照常 ----
    pSlider->setValue(0);
    pSlider->setFocus(Qt::OtherFocusReason);
    pump(50);
    expect(pSlider->hasFocus(), "fixture: the slider got the focus");
    wheelAccepted(pSlider);
    pump(100);
    expect(pSlider->value() != 0, "3: with the focus in it the level slider follows the wheel", QString::number(pSlider->value()));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 20261112 ZJH 走查修复二 项 4c 场景 tpxhintstale：撤销 / 重做还原之后、金字塔拉回「全部」之后，页面底部那一行提示不再写已经不成立的话
// ============================================================================
int scenarioHintStale(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("甲")), "node 甲 selected");
    dragRoi(pRig, shrunkRoi(pRig->roiShape, 4.0));
    expect(trainByClick(pRig), "fixture: 甲 trained (v2)");
    pRig->pCtl->setImageSource(TplImageSource::Train);
    pRig->settle();
    // ---- 金字塔：拖到第 1 层写「正在看金字塔层次」，拉回「全部」后这句要没 ----
    expect(openExtras(pRig), "extras expanded");
    QSlider* pSlider = pRig->pPage->findChild<QSlider*>(QStringLiteral("tplLevelSlider"));
    expect(pSlider && pSlider->isEnabled(), "fixture: the level slider is on");
    if (!pSlider) return 1;
    pSlider->setValue(1);
    pump(300);
    expect(pRig->pPage->hintShown().contains(QStringLiteral("正在看金字塔层次")), "fixture: viewing a level says so", pRig->pPage->hintShown());
    pSlider->setValue(0);
    pump(300);
    expect(!pRig->pPage->hintShown().contains(QStringLiteral("正在看金字塔层次")), "4c: back to 'all' the hint no longer says a level is being viewed", pRig->pPage->hintShown());
    // ---- 标准形状训成 v3：提示写「已生效 v3」；撤一次之后这句要没（线上已回 v2）；重做之后也不留旧话 ----
    pRig->pPage->setStandardShapeAsker([](StandardShapeSpec* pSpec) { pSpec->strKind = QStringLiteral("circle"); pSpec->dSize = 100.0; return true; });
    const int nDone = pRig->nTrainDone;
    expect(openExtras(pRig) && clickName(pRig, "tplStdShape"), "standard shape clicked");
    expect(waitTrained(pRig, nDone), "standard shape trained");
    expect(pRig->pCtl->onlineVersion() == 3 && pRig->pPage->hintShown().contains(QStringLiteral("已生效 v3")), "fixture: the hint says v3 is in effect", pRig->pPage->hintShown());
    QString strWhy;
    expect(pRig->pUndo->undo(&strWhy), "undo works", strWhy);
    pRig->settle();
    expect(pRig->pCtl->onlineVersion() == 2, "fixture: undo put v2 back", QString::number(pRig->pCtl->onlineVersion()));
    expect(!pRig->pPage->hintShown().contains(QStringLiteral("已生效 v3")), "4c: after undo the hint no longer says v3 is in effect", pRig->pPage->hintShown());
    expect(pRig->pUndo->redo(&strWhy), "redo works", strWhy);
    pRig->settle();
    // 20261112 ZJH 评审 I6：原来这里断言「不含已生效 v2」是空断言（重做后本来就没有 v2 那句）。换成具体内容：重做回 v3 之后线上是 v3、提示行里不留任何「已生效」旧话
    expect(pRig->pCtl->onlineVersion() == 3, "redo goes back to v3", QString::number(pRig->pCtl->onlineVersion()));
    expect(!pRig->pPage->hintShown().contains(QStringLiteral("已生效")), "4c: after redo the hint holds no stale 'in effect' sentence", pRig->pPage->hintShown());
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxhintstale2：多模板里勾「启用」又撤销——提示不再写「已启用」
int scenarioHintStale2(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Multi), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("多"), QStringLiteral("模板A")), "template A selected");
    QCheckBox* pBox = pRig->pPage->findChild<QCheckBox*>(QStringLiteral("tplTplOn"));
    expect(pBox && pBox->isChecked() && pBox->isEnabled(), "fixture: template A is on and the box can be clicked");
    expect(clickEnableBox(pRig), "disable clicked");   // 20261112 ZJH 停用
    pRig->settle();
    expect(clickEnableBox(pRig), "enable clicked");    // 20261112 ZJH 再启用
    pRig->settle();
    expect(pRig->pPage->hintShown().contains(QStringLiteral("已启用")), "fixture: the hint says the template was enabled", pRig->pPage->hintShown());
    QString strWhy;
    expect(pRig->pUndo->undo(&strWhy), "undo works", strWhy);
    pRig->settle();
    pBox = pRig->pPage->findChild<QCheckBox*>(QStringLiteral("tplTplOn"));
    expect(pBox && !pBox->isChecked(), "fixture: undo put the template back to off", pBox ? QString::number(pBox->isChecked()) : QString());
    expect(!pRig->pPage->hintShown().contains(QStringLiteral("已启用")), "4c: after undo the hint no longer says the template is enabled", pRig->pPage->hintShown());
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 20261112 ZJH 走查修复二 项 4b 场景 tpxshapedlg：「标准形状…」小对话框的两颗标准按钮是中文「确定 / 取消」（进程没装 Qt 译文，不改字就是英文 OK / Cancel）
// ============================================================================
int scenarioShapeDlg(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("乙")), "blank node selected");
    expect(openExtras(pRig), "extras expanded");
    QString strOk, strCancel;   // 20261112 ZJH 对话框里两颗按钮的字
    bool bSeen = false;         // 20261112 ZJH 看到了对话框
    // 20261112 ZJH 对话框弹出后（不装注入钩子：走真对话框）读两颗按钮的字，再点取消收掉
    QTimer::singleShot(500, [&] {
        auto* pDlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!pDlg) return;
        bSeen = true;
        if (auto* pBox = pDlg->findChild<QDialogButtonBox*>()) {
            if (QPushButton* pO = pBox->button(QDialogButtonBox::Ok)) strOk = pO->text();
            if (QPushButton* pC = pBox->button(QDialogButtonBox::Cancel)) strCancel = pC->text();
        }
        pDlg->reject();
    });
    expect(clickName(pRig, "tplStdShape"), "the standard shape button clicked");
    expect(bSeen, "fixture: the real dialog came up");
    expect(strOk == QStringLiteral("确定") && strCancel == QStringLiteral("取消"), "4b: the dialog's standard buttons are Chinese", strOk + QStringLiteral(" / ") + strCancel);
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 20261112 ZJH 走查修复二评审修复 项 6 场景 tpxhintmode：撤销 / 重做之后页面按当前状态重写提示行——取样 / 看金字塔层的模式还开着就写该模式的说明（不能被无关的撤销清掉），否则清掉已不成立的话
// ============================================================================
int scenarioHintMode(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("甲")), "node 甲 selected");
    dragRoi(pRig, shrunkRoi(pRig->roiShape, 4.0));
    expect(trainByClick(pRig), "fixture: 甲 trained (v2)");
    pRig->pCtl->setImageSource(TplImageSource::Current);   // 20261112 ZJH 取样要看着调机图
    pRig->settle();
    // ---- 与模板无关的一步撤销栈操作：写一个查找期参数（可撤销的一步）----
    const int nIdx0 = pRig->undoIndex();
    pRig->pCtl->setLive(QStringLiteral("minScore"), 0.7);
    pRig->settle();
    expect(pRig->undoIndex() == nIdx0 + 1, "fixture: writing a live param is one undo step", QString::number(pRig->undoIndex() - nIdx0));
    // ---- 取样模式开着时撤销这一步：取样说明还在（模式还开着）----
    QPushButton* pTouch = pRig->pPage->touchButton();
    expect(pTouch && pTouch->isEnabled(), "fixture: the touch button is enabled");
    if (!pTouch) return 1;
    pTouch->click();
    pump(100);
    expect(pRig->pPage->touchActive() && pRig->pPage->hintShown().contains(QStringLiteral("把鼠标停在件上")), "fixture: touch mode is on and the hint explains it", pRig->pPage->hintShown());
    QString strWhy;
    expect(pRig->pUndo->undo(&strWhy), "undo works", strWhy);
    pRig->settle();
    expect(pRig->pPage->touchActive(), "fixture: touch mode survives the unrelated undo");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("把鼠标停在件上")), "6: touch mode still on: the hint is rewritten to its explanation, not left empty", pRig->pPage->hintShown());
    expect(pRig->pUndo->redo(&strWhy), "redo works", strWhy);
    pRig->settle();
    expect(!pRig->pPage->touchActive() || pRig->pPage->hintShown().contains(QStringLiteral("把鼠标停在件上")), "6: after redo the hint still matches the touch mode", pRig->pPage->hintShown());
    pTouch->click();   // 20261112 ZJH 关取样
    pump(100);
    expect(!pRig->pPage->touchActive(), "fixture: touch mode off");
    // ---- 取样关着：撤销之后提示行里不留旧话（模式没开 = 清掉）----
    expect(pRig->pUndo->undo(&strWhy), "undo works again", strWhy);
    pRig->settle();
    expect(!pRig->pPage->hintShown().contains(QStringLiteral("把鼠标停在件上")) && !pRig->pPage->hintShown().contains(QStringLiteral("已生效")), "6: no mode on: nothing stale is left in the hint", pRig->pPage->hintShown());
    // ---- 只撤草稿那条路：取样开着，画一个新框再撤销（draftRestoredByUndo）——说明还在 ----
    pRig->pCtl->setImageSource(TplImageSource::Current);
    pRig->settle();
    pTouch->click();
    pump(100);
    expect(pRig->pPage->touchActive(), "fixture: touch mode on again");
    const int nIdxD = pRig->undoIndex();
    pRig->pCtl->onRoiDrawn(shrunkRoi(pRig->roiShape, 8.0));   // 20261112 ZJH 草稿里改一步（只进草稿，不碰方案）
    pRig->settle();
    // 20261112 复审建议 3：草稿步登记是延迟的——先等登记完成，且必须登记上（原来 if 不成立就静默跳过整段断言）
    expect(waitFor([&] { return pRig->undoIndex() > nIdxD; }, 5000), "fixture: the draft step is registered on the undo stack", QString::number(pRig->undoIndex() - nIdxD));
    expect(pRig->pUndo->undo(&strWhy), "undo of the draft step works", strWhy);
    pRig->settle();
    expect(pRig->pPage->touchActive() && pRig->pPage->hintShown().contains(QStringLiteral("把鼠标停在件上")), "6: the draft-only undo path also keeps the mode's explanation (touch mode still on)", pRig->pPage->hintShown());
    return g_nFails == 0 ? 0 : 1;
}

// ---------------------------------------------------------------------------- 20261112 ZJH 走查 D：单模板转多模板时版本记录跟着走
// 文件里的一个集中位置：读文件字节、单模板节点「甲」的清单、场景 tpxconvert
QByteArray fileBytesOf(const QString& strPath) {
    QFile f(strPath);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
// 20261112 ZJH 单模板节点（Layout::Bundle 里的「甲」）转成清单写法后的各份
QVector<TemplateItem> itemsOfNode(TpxRig* pRig, const QString& strNode) { return parseTemplates(pRig->param(strNode, keyTemplates())); }

int scenarioConvert(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("甲")), "node 甲 selected");   // 20261112 ZJH 甲：夹具里已有参考图与模型框、没有版本记录
    expect(trainByClick(pRig), "甲 trained once");
    expect(trainByClick(pRig), "甲 trained twice");
    const int nVerBefore = static_cast<int>(pRig->pCtl->versionRows().size());
    expect(nVerBefore >= 3, "fixture: 甲 has v1 (original) + two trained versions", QString::number(nVerBefore));
    const TemplateEntry* pSel = pRig->pCtl->current();
    const QString strPillBefore = pSel ? pRig->pCtl->pillOf(pSel->key()) : QString();
    expect(strPillBefore.startsWith(QLatin1Char('v')), "fixture: 甲 shows a version before the add", strPillBefore);
    const QString strOldManifest = manifestPathOf(pRig, QStringLiteral("甲"));
    const QByteArray baManifestBefore = fileBytesOf(strOldManifest);
    expect(!baManifestBefore.isEmpty(), "fixture: 甲 has a manifest on disk");
    const int nIdx0 = pRig->undoIndex();
    expect(clickAddTemplate(pRig), "a template was added to the single node");
    const QVector<TemplateItem> vecItems = itemsOfNode(pRig, QStringLiteral("甲"));
    expect(vecItems.size() == 2, "fixture: the node is now a list of two", QString::number(vecItems.size()));
    if (vecItems.size() != 2) return 1;
    const QString strName0 = vecItems[0].strName;   // 20261112 ZJH 原来那份收成的第 0 份
    expect(pRig->selectEntry(QStringLiteral("甲"), strName0), "the original template (slot 0) selected");
    expect(pRig->pCtl->versionRows().size() == nVerBefore + 1, "D: slot 0 lists the old versions plus one registered at the conversion", QString::number(pRig->pCtl->versionRows().size()));
    const TemplateEntry* pSlot0 = pRig->pCtl->current();
    const QString strPillSlot0 = pSlot0 ? pRig->pCtl->pillOf(pSlot0->key()) : QString();
    expect(strPillSlot0 == QStringLiteral("v%1").arg(nVerBefore + 1), "D: slot 0 is on the version registered at the conversion, not 'unregistered'", strPillSlot0);
    expect(!pRig->pCtl->lastBacktest().isEmpty(), "D: the last backtest moved along with the versions (not 'not backtested yet')");
    expect(pRig->pCtl->lastBacktest().value(QStringLiteral("version")).toInt() == nVerBefore + 1, "D: and is bound to the version registered at the conversion (the model did not change)", QString::number(pRig->pCtl->lastBacktest().value(QStringLiteral("version")).toInt()));
    expect(!QFile::exists(strOldManifest), "D: the old manifest is gone from the single node's key");
    expect(QFile::exists(manifestPathOf(pRig, QStringLiteral("甲#") + strName0)), "D: the manifest is now at slot 0's key");
    // ---- 旧版本标「单模板时期」、不给撤回（界面按钮灰 + 悬停写原因；访问层的回退接口也拒绝）；登记的这一版是线上、没有标 ----
    {
        const QVector<TplVersionRow> rows = pRig->pCtl->versionRows();   // 20261112 ZJH 新到旧
        int nEra = 0, nOnline = 0;
        for (const TplVersionRow& r : rows) {
            if (r.nVersion <= nVerBefore) {
                expect(r.strEra == QStringLiteral("单模板时期") && !r.strNoRevertWhy.isEmpty() && !r.bOnline, "D: an old version is marked single-era and not revertible", QString::number(r.nVersion));
                ++nEra;
            } else {
                expect(r.bOnline && r.strEra.isEmpty() && r.strNoRevertWhy.isEmpty(), "D: the version registered at the conversion is the online one and carries no era mark", QString::number(r.nVersion));
                ++nOnline;
            }
        }
        expect(nEra == nVerBefore && nOnline == 1, "D: every old version is marked, exactly one is registered", QStringLiteral("%1 / %2").arg(nEra).arg(nOnline));
        int nEraLabels = 0, nRevertButtons = 0, nRevertEnabled = 0;
        for (QLabel* pLab : pRig->pPage->findChildren<QLabel*>(QStringLiteral("tplVersionEra"))) { if (shown(pRig, pLab)) ++nEraLabels; }
        for (QPushButton* pBtn : pRig->pPage->findChildren<QPushButton*>()) {
            if (pBtn->text() != QStringLiteral("撤回到这一版") || !shown(pRig, pBtn)) continue;
            ++nRevertButtons;
            if (pBtn->isEnabled()) ++nRevertEnabled;
            expect(pBtn->toolTip().contains(QStringLiteral("单模板时期")), "D: the greyed revert button says why on hover", pBtn->toolTip());
        }
        expect(nEraLabels == nVerBefore, "D: each old version row carries the 'single-template era' tag", QString::number(nEraLabels));
        expect(nRevertButtons == nVerBefore && nRevertEnabled == 0, "D: and its revert button is greyed", QStringLiteral("%1 buttons, %2 enabled").arg(nRevertButtons).arg(nRevertEnabled));
        expect(!pRig->pCtl->revertTo(1), "D: the access layer refuses to revert to a single-era version too (not only a greyed button)");
        expect(pRig->pPage->hintShown().contains(QStringLiteral("单模板时期")), "D: and says why", pRig->pPage->hintShown());
        // ---- 盘上的版本清单里那几版带着明确的时期标记（不靠键集去猜）----
        const QJsonObject oManifest = QJsonDocument::fromJson(fileBytesOf(manifestPathOf(pRig, QStringLiteral("甲#") + strName0))).object();
        int nMarked = 0;
        for (const QJsonValue& v : oManifest.value(QStringLiteral("versions")).toArray()) { if (v.toObject().value(QStringLiteral("era")).toString() == QStringLiteral("single")) ++nMarked; }
        expect(nMarked == nVerBefore, "D: the manifest on disk marks the old versions with an explicit era", QString::number(nMarked));
        expect(oManifest.value(QStringLiteral("entry")).toString() == pRig->pCtl->current()->key(), "D: and records slot 0's entry key", oManifest.value(QStringLiteral("entry")).toString());
    }
    // ---- 撤销新增模板：清单迁回原键、内容与转换前逐字一致 ----
    const int nUndone = undoDownTo(pRig, nIdx0, 3);
    expect(pRig->undoIndex() == nIdx0 && nUndone >= 1, "undo went back before the add", QStringLiteral("%1 steps, index %2 vs %3").arg(nUndone).arg(pRig->undoIndex()).arg(nIdx0));
    expect(itemsOfNode(pRig, QStringLiteral("甲")).isEmpty(), "D: after the undo the node is a single template again");
    expect(pRig->selectEntry(QStringLiteral("甲")), "单 node selected again");
    expect(pRig->pCtl->versionRows().size() == nVerBefore, "D: after the undo the version table is as before the add", QString::number(pRig->pCtl->versionRows().size()));
    expect(pRig->pCtl->current() && pRig->pCtl->pillOf(pRig->pCtl->current()->key()) == strPillBefore, "D: and so is the status word", pRig->pCtl->current() ? pRig->pCtl->pillOf(pRig->pCtl->current()->key()) : QString());
    expect(fileBytesOf(strOldManifest) == baManifestBefore, "D: the manifest is back at the original key, byte for byte");
    expect(!QFile::exists(manifestPathOf(pRig, QStringLiteral("甲#") + strName0)), "D: nothing is left at the slot key");
    // ---- 重做：再迁过去 ----
    const int nRedone = redoAll(pRig, 3);
    expect(nRedone >= 1, "redo went forward again", QString::number(nRedone));
    expect(pRig->selectEntry(QStringLiteral("甲"), strName0), "slot 0 selected after redo");
    expect(pRig->pCtl->versionRows().size() == nVerBefore + 1, "D: after the redo slot 0 has the old versions plus the registered one", QString::number(pRig->pCtl->versionRows().size()));
    expect(!QFile::exists(strOldManifest) && QFile::exists(manifestPathOf(pRig, QStringLiteral("甲#") + strName0)), "D: after the redo the manifest is at slot 0's key again");
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxconvertlater：转换之后又做了事——在多模板里训练、撤回到登记的那一版、连撤到转换之前（转换之后做的版本留着、标多模板时期）、再重做（标记换回来、号不变）
int scenarioConvertLater(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    expect(pRig->selectEntry(QStringLiteral("甲")), "node 甲 selected");
    expect(trainByClick(pRig), "甲 trained once");
    expect(trainByClick(pRig), "甲 trained twice");
    const int nVerBefore = static_cast<int>(pRig->pCtl->versionRows().size());
    const TemplateEntry* pSel = pRig->pCtl->current();
    const QString strPillBefore = pSel ? pRig->pCtl->pillOf(pSel->key()) : QString();
    const int nIdx0 = pRig->undoIndex();
    expect(clickAddTemplate(pRig), "a template was added");
    const QVector<TemplateItem> vecItems = itemsOfNode(pRig, QStringLiteral("甲"));
    expect(vecItems.size() == 2, "fixture: the node is a list of two", QString::number(vecItems.size()));
    if (vecItems.size() != 2) return 1;
    const QString strName0 = vecItems[0].strName;
    expect(pRig->selectEntry(QStringLiteral("甲"), strName0), "slot 0 selected");
    // ---- 转换之后在多模板里训练：照样出新版本、成为线上 ----
    expect(trainByClick(pRig), "slot 0 trained after the conversion");
    expect(pRig->pCtl->versionRows().size() == nVerBefore + 2, "slot 0 has the old versions, the registered one and the new one", QString::number(pRig->pCtl->versionRows().size()));
    expect(pRig->pCtl->versionRows().value(0).bOnline && pRig->pCtl->versionRows().value(0).nVersion == nVerBefore + 2, "the new version is the online one");
    // ---- 撤回到转换时登记的那一版：它没有时期标记，能撤回 ----
    const int nRevertDone0 = pRig->nRevertDone;
    expect(pRig->pCtl->revertTo(nVerBefore + 1), "the version registered at the conversion can be reverted to");
    expect(waitFor([&] { return pRig->nRevertDone > nRevertDone0; }, 90000), "the revert finished");
    pRig->settle();
    expect(pRig->pCtl->current() && pRig->pCtl->pillOf(pRig->pCtl->current()->key()) == QStringLiteral("v%1").arg(nVerBefore + 1), "after the revert the registered version is the online one", pRig->pCtl->current() ? pRig->pCtl->pillOf(pRig->pCtl->current()->key()) : QString());
    // ---- 连撤到转换之前 ----
    const int nUndone = undoDownTo(pRig, nIdx0, 8);
    expect(pRig->undoIndex() == nIdx0, "undo went back before the add", QStringLiteral("%1 steps, index %2 vs %3").arg(nUndone).arg(pRig->undoIndex()).arg(nIdx0));
    expect(itemsOfNode(pRig, QStringLiteral("甲")).isEmpty(), "the node is a single template again");
    expect(pRig->selectEntry(QStringLiteral("甲")), "单 node selected again");
    {
        const QVector<TplVersionRow> rows = pRig->pCtl->versionRows();
        expect(rows.size() == nVerBefore + 1, "the old versions plus the one made after the conversion are listed", QString::number(rows.size()));
        for (const TplVersionRow& r : rows) {
            if (r.nVersion <= nVerBefore) expect(r.strEra.isEmpty() && r.strNoRevertWhy.isEmpty(), "an old version is revertible again", QString::number(r.nVersion));
            else expect(r.strEra == QStringLiteral("多模板时期") && !r.strNoRevertWhy.isEmpty(), "the version made after the conversion is marked multi-era and not revertible", QString::number(r.nVersion));
        }
        expect(pRig->pCtl->current() && pRig->pCtl->pillOf(pRig->pCtl->current()->key()) == strPillBefore, "the status word is as before the add", pRig->pCtl->current() ? pRig->pCtl->pillOf(pRig->pCtl->current()->key()) : QString());
        expect(!pRig->pCtl->revertTo(nVerBefore + 2), "and the access layer refuses to revert to it");
    }
    // ---- 重做到底：标记换回来、登记的那一版回到原来的号 ----
    const int nRedone = redoAll(pRig, 8);
    expect(nRedone >= 3, "redo went forward again", QString::number(nRedone));
    expect(pRig->selectEntry(QStringLiteral("甲"), strName0), "slot 0 selected after redo");
    {
        const QVector<TplVersionRow> rows = pRig->pCtl->versionRows();
        expect(rows.size() == nVerBefore + 2, "after the redo the table is as before the undo", QString::number(rows.size()));
        for (const TplVersionRow& r : rows) {
            if (r.nVersion <= nVerBefore) expect(r.strEra == QStringLiteral("单模板时期"), "an old version is single-era again", QString::number(r.nVersion));
            else expect(r.strEra.isEmpty() && r.strNoRevertWhy.isEmpty(), "a version of the list era carries no mark", QString::number(r.nVersion));
        }
        expect(pRig->pCtl->current() && pRig->pCtl->pillOf(pRig->pCtl->current()->key()) == QStringLiteral("v%1").arg(nVerBefore + 1), "after the redo the registered version is online again", pRig->pCtl->current() ? pRig->pCtl->pillOf(pRig->pCtl->current()->key()) : QString());
    }
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxconvertedge：边界——没训练过的原模板不造空清单（撤销 / 重做也不造）；目标名字的位置上躺着别人遗留的清单：新名字避开它、遗留清单一个字不动
int scenarioConvertEdge(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    // ---- 乙：空白节点，没训练过、没有版本记录 ----
    expect(pRig->selectEntry(QStringLiteral("乙")), "node 乙 (never trained) selected");
    expect(manifestFiles(pRig->strRecipes, QStringLiteral("*")) == 0, "fixture: no manifest anywhere");
    const int nIdx0 = pRig->undoIndex();
    expect(clickAddTemplate(pRig), "a template was added to the never-trained node");
    const QVector<TemplateItem> vecYi = itemsOfNode(pRig, QStringLiteral("乙"));
    expect(vecYi.size() == 2, "fixture: 乙 is a list of two", QString::number(vecYi.size()));
    expect(manifestFiles(pRig->strRecipes, QStringLiteral("*")) == 0, "D: nothing to move and nothing to register: no empty manifest was made");
    if (vecYi.size() == 2) {
        expect(pRig->selectEntry(QStringLiteral("乙"), vecYi[0].strName), "slot 0 of 乙 selected");
        expect(pRig->pCtl->versionRows().isEmpty(), "D: the never-trained slot 0 has no versions (nothing registered)");
        expect(pRig->pCtl->current() && pRig->pCtl->pillOf(pRig->pCtl->current()->key()) == QStringLiteral("未训练"), "and says 'not trained'", pRig->pCtl->current() ? pRig->pCtl->pillOf(pRig->pCtl->current()->key()) : QString());
    }
    undoDownTo(pRig, nIdx0, 3);
    expect(itemsOfNode(pRig, QStringLiteral("乙")).isEmpty() && manifestFiles(pRig->strRecipes, QStringLiteral("*")) == 0, "D: undo of the add leaves no manifest either");
    redoAll(pRig, 3);
    expect(itemsOfNode(pRig, QStringLiteral("乙")).size() == 2 && manifestFiles(pRig->strRecipes, QStringLiteral("*")) == 0, "D: nor does redo");
    // ---- 甲：训练过两次；它的清单名字「模板」的位置上躺着一份别的模板遗留的清单 ----
    expect(pRig->selectEntry(QStringLiteral("甲")), "node 甲 selected");
    expect(trainByClick(pRig), "甲 trained once");
    expect(trainByClick(pRig), "甲 trained twice");
    const int nVerBefore = static_cast<int>(pRig->pCtl->versionRows().size());
    TemplateEntry eGhost = *pRig->pCtl->current();
    eGhost.nTemplate = 0;
    eGhost.strTemplate = QStringLiteral("模板");
    const qv::TemplateVersionStore store(pRig->strRecipes, QStringLiteral("assets"));
    const QString strGhost = store.manifestPath(eGhost.strStation, eGhost.fileKey());   // 20261112 ZJH 遗留清单（甲#模板）
    {
        QFile f(strGhost);
        expect(f.open(QIODevice::WriteOnly), "fixture: a leftover manifest of a template that no longer exists");
        f.write(QStringLiteral("{\"entry\":\"%1\",\"versions\":[{\"v\":1,\"t\":0,\"user\":\"x\",\"note\":\"别人的\",\"kind\":\"train\",\"params\":{},\"files\":[]}]}").arg(eGhost.key()).toUtf8());
    }
    const QByteArray baGhost = fileBytesOf(strGhost);
    expect(clickAddTemplate(pRig), "a template was added to 甲");
    const QVector<TemplateItem> vecJia = itemsOfNode(pRig, QStringLiteral("甲"));
    expect(vecJia.size() == 2 && vecJia[0].strName != QStringLiteral("模板"), "D: the converted slot 0 does not take the name whose manifest is left on disk", vecJia.isEmpty() ? QString() : vecJia[0].strName);
    expect(fileBytesOf(strGhost) == baGhost, "D: the leftover manifest is untouched");
    if (vecJia.size() == 2) {
        expect(pRig->selectEntry(QStringLiteral("甲"), vecJia[0].strName), "slot 0 of 甲 selected");
        expect(pRig->pCtl->versionRows().size() == nVerBefore + 1, "D: slot 0 still gets its own history", QString::number(pRig->pCtl->versionRows().size()));
    }
    return g_nFails == 0 ? 0 : 1;
}

// 场景 tpxconvertbad：迁移失败——旧清单坏了：加之前就拒（方案没动、没有撤销步）；旧清单删不掉（只读）：整步不生效、方案与盘上都回到转换前
int scenarioConvertBad(const QString& strRoot) {
    g_nFails = 0;
    auto* pRig = new TpxRig();
    expect(pRig->setUp(strRoot, Layout::Bundle), "rig set up");
    // ---- 甲：旧清单坏了 ----
    expect(pRig->selectEntry(QStringLiteral("甲")), "node 甲 selected");
    expect(trainByClick(pRig), "甲 trained");
    const QString strManifestJia = manifestPathOf(pRig, QStringLiteral("甲"));
    expect(QFile::exists(strManifestJia), "fixture: 甲 has a manifest");
    {
        QFile f(strManifestJia);
        expect(f.open(QIODevice::WriteOnly | QIODevice::Truncate), "fixture: corrupt the manifest");
        f.write("{ this is not json");
    }
    const QByteArray baBad = fileBytesOf(strManifestJia);
    const int nIdx0 = pRig->undoIndex();
    expect(clickAddTemplate(pRig), "the add was clicked");
    expect(itemsOfNode(pRig, QStringLiteral("甲")).isEmpty(), "D: a corrupt manifest: the node is still a single template (the add did not take effect)");
    expect(pRig->undoIndex() == nIdx0, "D: and no undo step was made", QStringLiteral("%1 vs %2").arg(pRig->undoIndex()).arg(nIdx0));
    expect(fileBytesOf(strManifestJia) == baBad, "D: the corrupt manifest is untouched");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("版本清单")), "D: and the reason is shown", pRig->pPage->hintShown());
#ifdef Q_OS_WIN
    // ---- 丙：旧清单在、只读（Windows 上删不掉）：新清单写成功之后删旧的失败 → 整步回滚 ----
    expect(pRig->selectEntry(QStringLiteral("丙")), "node 丙 selected");
    pRig->pCtl->onRoiDrawn(pRig->roiShape);   // 20261112 ZJH 钉住的调机图是十字：框按十字的框训练（丙原来的框是圆的）
    expect(trainByClick(pRig), "丙 trained");
    const QString strManifestBing = manifestPathOf(pRig, QStringLiteral("丙"));
    expect(QFile::exists(strManifestBing), "fixture: 丙 has a manifest");
    const QByteArray baBing = fileBytesOf(strManifestBing);
    const QString strTemplatesBefore = pRig->param(QStringLiteral("丙"), keyTemplates());
    const int nIdxBing = pRig->undoIndex();
    expect(QFile::setPermissions(strManifestBing, QFileDevice::ReadOwner), "fixture: the manifest is read-only (can not be deleted)");
    expect(clickAddTemplate(pRig), "the add was clicked on 丙");
    QFile::setPermissions(strManifestBing, QFileDevice::ReadOwner | QFileDevice::WriteOwner);   // 20261112 ZJH 先还原权限（临时目录要能清掉）
    expect(itemsOfNode(pRig, QStringLiteral("丙")).isEmpty() && pRig->param(QStringLiteral("丙"), keyTemplates()) == strTemplatesBefore, "D: the whole step did not take effect: the node is single again, the templates parameter as before");
    expect(pRig->undoIndex() == nIdxBing, "D: no undo step was made", QStringLiteral("%1 vs %2").arg(pRig->undoIndex()).arg(nIdxBing));
    expect(fileBytesOf(strManifestBing) == baBing, "D: the old manifest is intact");
    expect(manifestFiles(pRig->strRecipes, QStringLiteral("*#*")) == 0, "D: no new manifest was left behind");
    expect(pRig->pPage->hintShown().contains(QStringLiteral("搬不过去")), "D: and the reason is shown", pRig->pPage->hintShown());
    // 20261112 ZJH 走查 D 回滚修：失败那一次没有把方案写脏——权限还原后再加一次能成，而且撤销栈只多这一步、之前的步都还在
    // （原来失败时用「回滚写」把方案改回去，快照与撤销基线对不上，下一步可撤销操作会被判成栈外写入、清空整个撤销栈：那样这里的下标会掉回 1）
    expect(clickAddTemplate(pRig), "the add was clicked on 丙 again (manifest writable now)");
    expect(itemsOfNode(pRig, QStringLiteral("丙")).size() == 2, "D: the second try takes effect: 丙 has two templates", QString::number(itemsOfNode(pRig, QStringLiteral("丙")).size()));
    expect(pRig->undoIndex() == nIdxBing + 1, "D: the failed try left the undo stack intact (exactly one more step, earlier steps kept)", QStringLiteral("%1 vs %2").arg(pRig->undoIndex()).arg(nIdxBing + 1));
    QString strWhyUndo;   // 20261112 ZJH 撤销失败的原因
    expect(pRig->pUndo->undo(&strWhyUndo), "D: and that step can be undone", strWhyUndo);
    pRig->settle();   // 20261112 ZJH 等撤销后的重列落地
    expect(itemsOfNode(pRig, QStringLiteral("丙")).isEmpty() && fileBytesOf(strManifestBing) == baBing, "D: undo puts the single template and its manifest back byte for byte");
#endif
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
    else if (strScenario == QStringLiteral("tpxbundlerev")) nRc = scenarioBundleRev(strRoot);
    else if (strScenario == QStringLiteral("tpxbundledraft")) nRc = scenarioBundleDraft(strRoot);
    else if (strScenario == QStringLiteral("tpxbundlefail")) nRc = scenarioBundleFail(strRoot);
    else if (strScenario == QStringLiteral("tpxbundleasset")) nRc = scenarioBundleAssets(strRoot, false);
    else if (strScenario == QStringLiteral("tpxbundlescoped")) nRc = scenarioBundleAssets(strRoot, true);
    else if (strScenario == QStringLiteral("tpxbundlectx")) nRc = scenarioBundleCtx(strRoot);
    else if (strScenario == QStringLiteral("tpxrenamekeys")) nRc = scenarioRenameKeys(strRoot);
    else if (strScenario == QStringLiteral("tpxhistorychain")) nRc = scenarioHistoryChain(strRoot);
    else if (strScenario == QStringLiteral("tpxdeletehistory")) nRc = scenarioDeleteHistory(strRoot);
    else if (strScenario == QStringLiteral("tpxdeletefresh")) nRc = scenarioDeleteFresh(strRoot);
    else if (strScenario == QStringLiteral("tpxrenamefail")) nRc = scenarioRenameFail(strRoot);
    else if (strScenario == QStringLiteral("tpxdeleteredofail")) nRc = scenarioDeleteRedoFail(strRoot);
    else if (strScenario == QStringLiteral("tpxdeleteowner")) nRc = scenarioDeleteOwner(strRoot);
    else if (strScenario == QStringLiteral("tpxownerunknown")) nRc = scenarioOwnerUnknown(strRoot);
    else if (strScenario == QStringLiteral("tpxstdshapeundo")) nRc = scenarioStdShapeUndo(strRoot);
    else if (strScenario == QStringLiteral("tpxgenundo")) nRc = scenarioGenUndo(strRoot);
    else if (strScenario == QStringLiteral("tpxgenseqa")) nRc = scenarioGenSeqA(strRoot);
    else if (strScenario == QStringLiteral("tpxgenseqb2")) nRc = scenarioGenSeqB2(strRoot);
    else if (strScenario == QStringLiteral("tpxgenseqc")) nRc = scenarioGenSeqC(strRoot);
    else if (strScenario == QStringLiteral("tpxgenseqi3")) nRc = scenarioGenSeqI3(strRoot);
    else if (strScenario == QStringLiteral("tpxgenfull")) nRc = scenarioGenFull(strRoot);
    else if (strScenario == QStringLiteral("tpxgenconsist")) nRc = scenarioGenConsist(strRoot);
    else if (strScenario == QStringLiteral("tpxwheel")) nRc = scenarioWheel(strRoot);   // 20261112 ZJH 走查修复二项 3：右栏滚轮守卫
    else if (strScenario == QStringLiteral("tpxhintstale")) nRc = scenarioHintStale(strRoot);   // 20261112 ZJH 走查修复二项 4c：提示行不留旧话
    else if (strScenario == QStringLiteral("tpxhintstale2")) nRc = scenarioHintStale2(strRoot);
    else if (strScenario == QStringLiteral("tpxhintmode")) nRc = scenarioHintMode(strRoot);   // 20261112 ZJH 评审项 6：撤销后按当前模式重写提示
    else if (strScenario == QStringLiteral("tpxshapedlg")) nRc = scenarioShapeDlg(strRoot);   // 20261112 ZJH 走查修复二项 4b：标准形状框按钮中文
    else if (strScenario == QStringLiteral("tpxstaleretrain")) nRc = scenarioStaleRetrain(strRoot);
    else if (strScenario == QStringLiteral("tpxstdshapefresh")) nRc = scenarioStdShapeFresh(strRoot);
    else if (strScenario == QStringLiteral("tpxnamehide")) nRc = scenarioNameHide(strRoot);
    else if (strScenario == QStringLiteral("tpxnameclick")) nRc = scenarioNameClick(strRoot);
    else if (strScenario == QStringLiteral("tpxcrossnode")) nRc = scenarioCrossNode(strRoot);
    else if (strScenario == QStringLiteral("tpxaddskip")) nRc = scenarioAddSkip(strRoot);
    else if (strScenario == QStringLiteral("tpxmultiorigin")) nRc = scenarioMultiOrigin(strRoot);
    else if (strScenario == QStringLiteral("tpxbundlerepack")) nRc = scenarioBundleRepack(strRoot);
    else if (strScenario == QStringLiteral("tpxbundlestale")) nRc = scenarioBundleStale(strRoot);
    else if (strScenario == QStringLiteral("tpxbundlelevel")) nRc = scenarioBundleLevel(strRoot);
    else if (strScenario == QStringLiteral("tpxbundlenested")) nRc = scenarioBundleNested(strRoot);
    else if (strScenario == QStringLiteral("tpxbundlemisc")) nRc = scenarioBundleMisc(strRoot);
    else if (strScenario == QStringLiteral("tpxmultidropped")) nRc = scenarioMultiDropped(strRoot);
    else if (strScenario == QStringLiteral("tpxbundlesplit")) nRc = scenarioBundleSplit(strRoot);
    else if (strScenario == QStringLiteral("tpxmultisplit")) nRc = scenarioMultiSplit(strRoot);
    else if (strScenario == QStringLiteral("tpxmultibundle")) nRc = scenarioMultiBundle(strRoot);
    else if (strScenario == QStringLiteral("tpxrename")) nRc = scenarioRename(strRoot);
    else if (strScenario == QStringLiteral("tpxshape")) nRc = scenarioShape(strRoot);
    else if (strScenario == QStringLiteral("tpxhealth")) nRc = scenarioHealth(strRoot);
    else if (strScenario == QStringLiteral("tpxlevel")) nRc = scenarioLevel(strRoot);
    else if (strScenario == QStringLiteral("tpxmulti")) nRc = scenarioMulti(strRoot);
    else if (strScenario == QStringLiteral("tpxsuggest")) nRc = scenarioSuggest(strRoot);
    else if (strScenario == QStringLiteral("tpxuntrainedon")) nRc = scenarioUntrainedOn(strRoot);
    else if (strScenario == QStringLiteral("tpxfollowmulti")) nRc = scenarioFollowMulti(strRoot);
    else if (strScenario == QStringLiteral("tpxsteps")) nRc = scenarioSteps(strRoot);
    else if (strScenario == QStringLiteral("tpxperm")) nRc = scenarioPerm(strRoot);
    else if (strScenario == QStringLiteral("tpxpermtpl")) nRc = scenarioPermTpl(strRoot);
    else if (strScenario == QStringLiteral("tpxshot")) nRc = scenarioShot(strRoot);
    else if (strScenario == QStringLiteral("tpxconvert")) nRc = scenarioConvert(strRoot);   // 20261112 ZJH 走查 D：单模板转多模板时版本记录跟着走
    else if (strScenario == QStringLiteral("tpxconvertlater")) nRc = scenarioConvertLater(strRoot);
    else if (strScenario == QStringLiteral("tpxconvertedge")) nRc = scenarioConvertEdge(strRoot);
    else if (strScenario == QStringLiteral("tpxconvertbad")) nRc = scenarioConvertBad(strRoot);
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

TEST_CASE("S3-fix bundle import: target with its own reference image + versions keeps its file byte-identical, revert to v1 reads the original, two imports = two versions with two file sets") {
    checkScenario("tpxbundlerev");
}

TEST_CASE("S3-fix bundle import with a draft present and no picture: the draft is replaced by the bundle's content, the picture becomes the bundle's reference image, undo brings the old draft back") {
    checkScenario("tpxbundledraft");
}

TEST_CASE("S3-fix bundle failures: wrong type / version / unreadable image refuse with the reason and change nothing; unwritable save target; dirty-draft save hint; retrain debounce held while the file box is open; skipped params stay in the right column") {
    checkScenario("tpxbundlefail");
}

TEST_CASE("S3-fix bundle import lands its files in the recipe's asset dir (and in the shared assets for a solution-scoped station)") {
    checkScenario("tpxbundleasset");
    checkScenario("tpxbundlescoped");
}

TEST_CASE("S3-fix bundle export with the hook's recipes dir different from the global one: single node and one multi-template item both find their reference image, the missing-file wording differs from 'never modelled'") {
    checkScenario("tpxbundlesplit");
    checkScenario("tpxmultisplit");
}

TEST_CASE("S3c N1 rename keys: a case-only rename keeps the history and makes no .orphan; a rename that lands in another live template's version file is refused") {
    checkScenario("tpxrenamekeys");
}

TEST_CASE("S3c N2 history chain: rename, add (the old name is free again), train, then undo / redo everything: every template keeps its own history") {
    checkScenario("tpxhistorychain");
}

TEST_CASE("S3c N2 delete history: delete a template with history, add one with the same name, undo the add and the delete: the history is back") {
    checkScenario("tpxdeletehistory");
}

TEST_CASE("S3d R1 delete a never-trained template, add one with the same name, train, undo to before the delete (empty version table) and redo (its own history, no stray .orphan)") {
    checkScenario("tpxdeletefresh");
}

TEST_CASE("S3d R2 a rename whose version manifest can not be moved is rolled back: name unchanged, no undo step, the reason is shown") {
    checkScenario("tpxrenamefail");
}

TEST_CASE("S3d R3 redoing a delete fails as a whole when its manifest can not be set aside") {
    checkScenario("tpxdeleteredofail");
}

TEST_CASE("S3d suggestion 6 deleting a template does not take a manifest that records someone else") {
    checkScenario("tpxdeleteowner");
}

TEST_CASE("S3d suggestion 4 a name whose manifest has no entry key (unknown owner) is refused") {
    checkScenario("tpxownerunknown");
}

TEST_CASE("S3d suggestion 1 after standard shape train / undo / undo the new box on the setup image trains (no stale mark); a marked draft on another picture arms no debounce") {
    checkScenario("tpxstdshapeundo");
    checkScenario("tpxstaleretrain");
}

TEST_CASE("P1b B1 failed standard shape, undo, two hand drags, a passing training, undo: the box dragged on the generated picture is not put onto the training picture and no other step is lost") {
    checkScenario("tpxgenseqa");
}

TEST_CASE("P1c R4 sequence c: failed standard shape, a drag on the generated picture, a passing training, then undo / redo everything: steps that cannot put a generated draft back say so, nothing is lost") {
    checkScenario("tpxgenseqc");
}

TEST_CASE("P1b B2 a failed bundle import then a passing standard shape: undoing the training leaves a clean draft, redoing the failed import's draft step never puts generated coordinates on another picture") {
    checkScenario("tpxgenseqb2");
}

TEST_CASE("P1b I3 hand-dragged box and mask, a failed bundle import, undo it, a passing training, undo the training: the hand-dragged draft is put back as before") {
    checkScenario("tpxgenseqi3");
}

TEST_CASE("P1b I2 on a full undo stack a passing standard shape is still one undo step and one redo step") {
    checkScenario("tpxgenfull");
}

TEST_CASE("P1b invariant: a failed standard shape's draft step is only put back while its generated picture is on screen") {
    checkScenario("tpxgenconsist");
}

TEST_CASE("fix B standard shape / bundle import with a trained version: picture + box + training are one undo step; one undo puts the old version back with a clean draft, one redo the new one") {
    checkScenario("tpxgenundo");
}

TEST_CASE("walkfix2 wheel: spin boxes, combo boxes and the pyramid slider in the template page's side column do not eat the wheel and do not change without keyboard focus; with the focus they change as usual") {
    checkScenario("tpxwheel");
}

TEST_CASE("walkfix2 hint: after undo / redo and after the pyramid slider goes back to 'all' the page's hint line does not keep a sentence that is no longer true (v3 in effect, template enabled, viewing a level)") {
    checkScenario("tpxhintstale");
    checkScenario("tpxhintstale2");
}

TEST_CASE("walkfix2 review 6: an undo / redo that does not concern the template does not blank the explanation of the touch mode that is still on; the hint is rewritten from the current state") {
    checkScenario("tpxhintmode");
}

TEST_CASE("walkfix2 4b: the standard shape dialog's OK / Cancel buttons read in Chinese (the process has no Qt translation)") {
    checkScenario("tpxshapedlg");
}

TEST_CASE("S3d suggestion 2 standard shape starts a fresh draft (the bundle's mask and locating point are not trained into it)") {
    checkScenario("tpxstdshapefresh");
}

TEST_CASE("S3d the name box with a focused half-typed name does not rename when the whole page is hidden") {
    checkScenario("tpxnamehide");
}

TEST_CASE("S3e name box: typing a new name without Enter and really clicking another template / a button commits the name onto the template it was typed for") {
    checkScenario("tpxnameclick");
}

TEST_CASE("S3d cross-node file key collision: undoing a rename onto a live node's manifest is refused") {
    checkScenario("tpxcrossnode");
}

TEST_CASE("S3c N2 add skip: a new template does not take a name whose version manifest is left on disk") {
    checkScenario("tpxaddskip");
}

TEST_CASE("S3c N3 multi-template import of a zero-offset bundle clears the template's old origin") {
    checkScenario("tpxmultiorigin");
}

TEST_CASE("S3c N5 saving a bundle again into the same folder leaves no stale mask, and the imported template has none") {
    checkScenario("tpxbundlerepack");
}

TEST_CASE("S3c N6 a bundle draft whose picture is gone refuses to train (reason shown) until the bundle is loaded again") {
    checkScenario("tpxbundlestale");
}

TEST_CASE("S3c suggestion 2 importing a bundle while viewing a pyramid level leaves the level view") {
    checkScenario("tpxbundlelevel");
}

TEST_CASE("S3c suggestion 5 when the list changes while the file box is open, saving / loading a bundle is dropped and nothing is left behind") {
    checkScenario("tpxbundlenested");
}

TEST_CASE("S3c suggestions 1 / 3 / 4 the picture becomes the training image after a bundle trained, warnings are cleared, the no-picture text covers loaded images") {
    checkScenario("tpxbundlemisc");
}

TEST_CASE("S3c suggestion 3 multi-template import names the node-level modelling parameters that could not be applied") {
    checkScenario("tpxmultidropped");
}

TEST_CASE("S3-fix station gate: when the workbench station differs from the selected entry's, standard shape / import / train do not change the picture, leave no draft and do not train") {
    checkScenario("tpxbundlectx");
}

TEST_CASE("S3-fix multi-template bundle: one template saved as a bundle and loaded into a single node and back; a disabled template stays disabled through train / revert") {
    checkScenario("tpxmultibundle");
}

TEST_CASE("S3-fix multi-template rename: versions and the draft move with the name, one undo / redo step, leftover manifests are set aside, a half-typed name is not committed by a rebuild") {
    checkScenario("tpxrename");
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

TEST_CASE("walkfix3 D single template -> list: the old versions follow the template to its new key (slot 0 lists them plus one registered at the conversion), undo moves the manifest back byte for byte, redo moves it again") {
    checkScenario("tpxconvert");
}

TEST_CASE("walkfix3 D single -> list then train / revert / undo everything / redo: the registered version can be reverted to, versions made after the conversion are marked multi-era after the undo, the table is identical after the redo") {
    checkScenario("tpxconvertlater");
}

TEST_CASE("walkfix3 D single -> list edge cases: a never-trained original makes no empty manifest (also through undo / redo); a leftover manifest at the target name is skipped and left untouched") {
    checkScenario("tpxconvertedge");
}

TEST_CASE("walkfix3 D single -> list failures: a corrupt old manifest refuses the add before anything changes; an old manifest that can not be removed rolls the whole step back (solution and disk as before)") {
    checkScenario("tpxconvertbad");
}

TEST_CASE("P1b E real evaluator: numMatches=1 with a weaker part at the training position and an intact part elsewhere, the drawn box never follows the first result (not even before the multi check returns), nor with taught cavities and a single part; training without a drag trains the online area") {
    checkScenario("tpxfollowmulti");
}

TEST_CASE("fix C an untrained template (no reference image) can not be enabled for the production line: the box is greyed with a reason, a forced click is refused with a hint and no undo step; training enables it, undoing the training never leaves it enabled") {
    checkScenario("tpxuntrainedon");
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

// 20261111 ZJH S3 修：纯逻辑——readTemplateBundle（把包读成内存内容，不写任何文件，不认的参数记下，坏包说原因且不交出半截内容）
TEST_CASE("S3-fix readTemplateBundle: content in memory (image, box, mask, params), unknown / path keys skipped and named, every bad bundle refused with its reason and nothing handed out") {
    qv::ToolRegistry& reg = unitRegistry();
    QTemporaryDir tmp;   // 20261111 ZJH 临时根
    REQUIRE(tmp.isValid());
    const QString strRecipes = tmp.path() + QStringLiteral("/recipes");
    QDir().mkpath(strRecipes + QStringLiteral("/assets/S"));
    HalconCpp::HImage img;   // 20261111 ZJH 参考图（十字，480 × 360）
    QVariantMap roi;         // 20261111 ZJH 模型框
    REQUIRE(shapeScene(QStringLiteral("cross"), 110.0, 480, 360, &img, &roi));
    img.WriteImage("png", 0, (strRecipes + QStringLiteral("/assets/S/n.ref.png")).toStdString().c_str());
    HalconCpp::HRegion hoMask;   // 20261111 ZJH 掩模：21 × 21 的方块
    hoMask.GenRectangle1(10.0, 10.0, 30.0, 30.0);
    hoMask.WriteRegion((strRecipes + QStringLiteral("/assets/S/n.mask.hobj")).toStdString().c_str());
    qv::Solution sol;
    qv::StationDef st;
    st.strName = QStringLiteral("S");
    qv::FlowNode n = mk(QStringLiteral("n"), QStringLiteral("ShapeMatch"));
    n.params.set(QStringLiteral("refImage"), QStringLiteral("assets/S/n.ref.png"));
    n.params.set(QStringLiteral("maskFile"), QStringLiteral("assets/S/n.mask.hobj"));
    n.params.set(QStringLiteral("modelRoi"), roi);
    n.params.set(QStringLiteral("numLevels"), 3);
    st.flow.nodes << n;
    sol.stations.push_back(st);
    const QString strDir = tmp.path() + QStringLiteral("/pkg");
    QString strErr;
    REQUIRE(exportTemplate(sol, reg, QStringLiteral("S"), QStringLiteral("n"), strDir, &strErr, strRecipes));
    // ---- 好包 ----
    BundleContent c;
    REQUIRE(readTemplateBundle(reg, QStringLiteral("ShapeMatch"), strDir, &c, &strErr));
    CHECK(c.hoRef.IsInitialized());
    CHECK(c.hoRef.Width().L() == 480);
    CHECK(c.roiModel == roi);
    CHECK(c.mapParams.value(QStringLiteral("numLevels")).toInt() == 3);
    CHECK_FALSE(c.mapParams.contains(QStringLiteral("modelRoi")));   // 20261111 ZJH 模型框单放
    CHECK_FALSE(c.mapParams.contains(QStringLiteral("refImage")));   // 20261111 ZJH 路径键不带
    CHECK(c.lstSkipped.isEmpty());
    CHECK(c.bHasMask);
    CHECK(c.hoMask.Area().L() == 441);
    CHECK_FALSE(c.bHasClutter);
    // ---- 包里多出的键：规格里没有的、路径键都进 lstSkipped（排好序），认的照收 ----
    REQUIRE(craftBundle(strDir, tmp.path() + QStringLiteral("/pkg_extra"), [](QJsonObject* o) {
        QJsonObject oParams = o->value(QStringLiteral("params")).toObject();
        oParams.insert(QStringLiteral("bogusParam"), 7);
        oParams.insert(QStringLiteral("refImage"), QStringLiteral("elsewhere.png"));
        o->insert(QStringLiteral("params"), oParams);
    }));
    BundleContent cExtra;
    REQUIRE(readTemplateBundle(reg, QStringLiteral("ShapeMatch"), tmp.path() + QStringLiteral("/pkg_extra"), &cExtra, &strErr));
    CHECK(cExtra.lstSkipped == QStringList{QStringLiteral("bogusParam"), QStringLiteral("refImage")});
    CHECK(cExtra.mapParams.value(QStringLiteral("numLevels")).toInt() == 3);
    // ---- 坏包：每种都拒绝并说原因，*pOut 不动 ----
    const auto fnRefuse = [&](const QString& strType, const QString& strPkg, const QString& strWantInErr, const char* szWhat) {
        BundleContent cBad;
        QString strBadErr;
        CHECK_MESSAGE(!readTemplateBundle(reg, strType, strPkg, &cBad, &strBadErr), szWhat);
        CHECK_MESSAGE(strBadErr.contains(strWantInErr), szWhat << ": " << strBadErr.toStdString());
        CHECK_MESSAGE(!cBad.hoRef.IsInitialized(), szWhat << ": nothing handed out");
    };
    fnRefuse(QStringLiteral("NccMatch"), strDir, QStringLiteral("ShapeMatch"), "wrong tool type");
    QDir().mkpath(tmp.path() + QStringLiteral("/empty"));
    fnRefuse(QStringLiteral("ShapeMatch"), tmp.path() + QStringLiteral("/empty"), QStringLiteral("template.json"), "no template.json");
    REQUIRE(craftBundle(strDir, tmp.path() + QStringLiteral("/pkg_ver"), [](QJsonObject* o) { o->insert(QStringLiteral("version"), 99); }));
    fnRefuse(QStringLiteral("ShapeMatch"), tmp.path() + QStringLiteral("/pkg_ver"), QStringLiteral("99"), "wrong version");
    REQUIRE(craftBundle(strDir, tmp.path() + QStringLiteral("/pkg_noref"), [](QJsonObject*) {}));
    QFile::remove(tmp.path() + QStringLiteral("/pkg_noref/ref.png"));
    fnRefuse(QStringLiteral("ShapeMatch"), tmp.path() + QStringLiteral("/pkg_noref"), QStringLiteral("参考图"), "no reference image");
    REQUIRE(craftBundle(strDir, tmp.path() + QStringLiteral("/pkg_badpng"), [](QJsonObject*) {}));
    {
        QFile f(tmp.path() + QStringLiteral("/pkg_badpng/ref.png"));
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("not a png");
    }
    fnRefuse(QStringLiteral("ShapeMatch"), tmp.path() + QStringLiteral("/pkg_badpng"), QStringLiteral("读不出来"), "broken reference image");
    REQUIRE(craftBundle(strDir, tmp.path() + QStringLiteral("/pkg_badmask"), [](QJsonObject*) {}));
    {
        QFile f(tmp.path() + QStringLiteral("/pkg_badmask/mask.hobj"));
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("not a region");
    }
    fnRefuse(QStringLiteral("ShapeMatch"), tmp.path() + QStringLiteral("/pkg_badmask"), QStringLiteral("读不出来"), "broken mask");
    // ---- 「路径填着而文件不在」与「没建过模」的说法不同（评审 S7②）----
    qv::FlowNode* pNode = sol.stations[0].flow.node(QStringLiteral("n"));
    pNode->params.set(QStringLiteral("refImage"), QStringLiteral("assets/S/gone.ref.png"));
    QString strWhy;
    CHECK_FALSE(canExportTemplate(sol, reg, QStringLiteral("S"), QStringLiteral("n"), &strWhy, strRecipes));
    CHECK(strWhy.contains(QStringLiteral("参考图文件不在")));
    pNode->params.set(QStringLiteral("refImage"), QString());
    CHECK_FALSE(canExportTemplate(sol, reg, QStringLiteral("S"), QStringLiteral("n"), &strWhy, strRecipes));
    CHECK(strWhy.contains(QStringLiteral("还没建过模")));
}

// 20261111 ZJH S3 修：纯逻辑——exportTemplateItem（多模板里的某一份存成包）与它的往返
TEST_CASE("S3-fix exportTemplateItem: one template of a multi-template node saved as a bundle (its own image / box, origin as an offset from the training centroid), refusals say why, round trip through readTemplateBundle") {
    qv::ToolRegistry& reg = unitRegistry();
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strRecipes = tmp.path() + QStringLiteral("/recipes");
    QDir().mkpath(strRecipes + QStringLiteral("/assets/S"));
    HalconCpp::HImage img;
    QVariantMap roi;
    REQUIRE(shapeScene(QStringLiteral("cross"), 110.0, 480, 360, &img, &roi));   // 20261111 ZJH 十字居中：训练域重心 ≈ (180, 240)
    img.WriteImage("png", 0, (strRecipes + QStringLiteral("/assets/S/a.ref.png")).toStdString().c_str());
    img.WriteImage("png", 0, (strRecipes + QStringLiteral("/assets/S/d.ref.png")).toStdString().c_str());
    QVector<TemplateItem> vec;   // 20261111 ZJH A：有参考图 + 原点；B：空白；C：路径填着文件不在；D：有参考图、没设原点
    {
        TemplateItem a; a.strName = QStringLiteral("A"); a.strRefImage = QStringLiteral("assets/S/a.ref.png"); a.roiModel = roi; a.bHasOrigin = true; a.dOriginRow = 250.0; a.dOriginCol = 330.0;
        TemplateItem b; b.strName = QStringLiteral("B");
        TemplateItem cc; cc.strName = QStringLiteral("C"); cc.strRefImage = QStringLiteral("assets/S/gone.ref.png"); cc.roiModel = roi;
        TemplateItem d; d.strName = QStringLiteral("D"); d.strRefImage = QStringLiteral("assets/S/d.ref.png"); d.roiModel = roi;
        vec << a << b << cc << d;
    }
    qv::Solution sol;
    qv::StationDef st;
    st.strName = QStringLiteral("S");
    qv::FlowNode n = mk(QStringLiteral("多"), QStringLiteral("ShapeMatch"));
    n.params.set(keyTemplates(), serializeTemplates(vec));
    n.params.set(QStringLiteral("numLevels"), 4);
    st.flow.nodes << n;
    sol.stations.push_back(st);
    QString strWhy;
    CHECK(canExportTemplateItem(sol, reg, QStringLiteral("S"), QStringLiteral("多"), 0, &strWhy, strRecipes));
    CHECK_FALSE(canExportTemplateItem(sol, reg, QStringLiteral("S"), QStringLiteral("多"), 1, &strWhy, strRecipes));
    CHECK(strWhy.contains(QStringLiteral("还没建过模")));
    CHECK_FALSE(canExportTemplateItem(sol, reg, QStringLiteral("S"), QStringLiteral("多"), 2, &strWhy, strRecipes));
    CHECK(strWhy.contains(QStringLiteral("参考图文件不在")));
    CHECK_FALSE(canExportTemplateItem(sol, reg, QStringLiteral("S"), QStringLiteral("多"), 9, &strWhy, strRecipes));
    CHECK(strWhy.contains(QStringLiteral("节点没有这一份模板")));
    CHECK_FALSE(canExportTemplateItem(sol, reg, QStringLiteral("S"), QStringLiteral("没有这个节点"), 0, &strWhy, strRecipes));
    // ---- 拒绝时不建目录 ----
    QString strErr;
    CHECK_FALSE(exportTemplateItem(sol, reg, QStringLiteral("S"), QStringLiteral("多"), 1, tmp.path() + QStringLiteral("/pkg_b"), &strErr, strRecipes));
    CHECK(strErr.contains(QStringLiteral("还没建过模")));
    CHECK_FALSE(QDir(tmp.path() + QStringLiteral("/pkg_b")).exists());
    // ---- A：自己的图与框；原点 (250, 330) 换算成相对训练域重心 (≈180, ≈240) 的偏移 ≈ (70, 90)；节点级的建模参数跟着带 ----
    REQUIRE(exportTemplateItem(sol, reg, QStringLiteral("S"), QStringLiteral("多"), 0, tmp.path() + QStringLiteral("/pkg_a"), &strErr, strRecipes));
    BundleContent cA;
    REQUIRE(readTemplateBundle(reg, QStringLiteral("ShapeMatch"), tmp.path() + QStringLiteral("/pkg_a"), &cA, &strErr));
    CHECK(cA.roiModel == roi);
    CHECK(cA.hoRef.Width().L() == 480);
    CHECK(std::abs(cA.mapParams.value(QStringLiteral("originRow")).toDouble() - 70.0) < 3.0);
    CHECK(std::abs(cA.mapParams.value(QStringLiteral("originCol")).toDouble() - 90.0) < 3.0);
    CHECK(cA.mapParams.value(QStringLiteral("numLevels")).toInt() == 4);
    // ---- D：没设原点 → 偏移恰为 0 ----
    REQUIRE(exportTemplateItem(sol, reg, QStringLiteral("S"), QStringLiteral("多"), 3, tmp.path() + QStringLiteral("/pkg_d"), &strErr, strRecipes));
    BundleContent cD;
    REQUIRE(readTemplateBundle(reg, QStringLiteral("ShapeMatch"), tmp.path() + QStringLiteral("/pkg_d"), &cD, &strErr));
    CHECK(cD.mapParams.value(QStringLiteral("originRow")).toDouble() == 0.0);
    CHECK(cD.mapParams.value(QStringLiteral("originCol")).toDouble() == 0.0);
    // ---- 存不下：目录建不出来（路径中间有一段是文件）----
    {
        QFile f(tmp.path() + QStringLiteral("/afile.txt"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("x");
    }
    CHECK_FALSE(exportTemplateItem(sol, reg, QStringLiteral("S"), QStringLiteral("多"), 0, tmp.path() + QStringLiteral("/afile.txt/sub"), &strErr, strRecipes));
    CHECK(strErr.contains(QStringLiteral("建不了目录")));
}

// 20261111 ZJH S3 修：纯逻辑——版本库改名迁移与收成 .orphan（评审 I7）
TEST_CASE("S3-fix TemplateVersionStore::renameEntry / archiveEntry: versions and last backtest move with the entry key rewritten, a taken target is refused untouched, an archived manifest is not inherited, names can not leave the versions dir") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    qv::TemplateVersionStore store(tmp.path(), QStringLiteral("assets"));
    QString strErr;
    qv::TemplateVersion v1;   // 20261111 ZJH 两版
    v1.strKind = QStringLiteral("train");
    v1.strNote = QStringLiteral("n1");
    v1.params = QVariantMap{{"a", 1}};
    REQUIRE(store.append(QStringLiteral("S"), QStringLiteral("x#A"), QStringLiteral("S/x#A"), &v1, &strErr));
    qv::TemplateVersion v2 = v1;
    v2.strNote = QStringLiteral("n2");
    REQUIRE(store.append(QStringLiteral("S"), QStringLiteral("x#A"), QStringLiteral("S/x#A"), &v2, &strErr));
    REQUIRE(store.setLastBacktest(QStringLiteral("S"), QStringLiteral("x#A"), QStringLiteral("S/x#A"), QJsonObject{{"pass", true}}, &strErr));
    // ---- 迁移：旧清单没了、新清单在、版本与最近回测都搬过去、清单里的条目键换成新的 ----
    REQUIRE(store.renameEntry(QStringLiteral("S"), QStringLiteral("x#A"), QStringLiteral("x#B"), QStringLiteral("S/x#B"), &strErr));
    CHECK_FALSE(QFile::exists(store.manifestPath(QStringLiteral("S"), QStringLiteral("x#A"))));
    CHECK(QFile::exists(store.manifestPath(QStringLiteral("S"), QStringLiteral("x#B"))));
    QVector<qv::TemplateVersion> vecOut;
    QJsonObject last;
    REQUIRE(store.load(QStringLiteral("S"), QStringLiteral("x#B"), &vecOut, &last, &strErr, QStringLiteral("S/x#B")));
    REQUIRE(vecOut.size() == 2);
    CHECK(vecOut[1].strNote == QStringLiteral("n2"));
    CHECK(last.value(QStringLiteral("pass")).toBool());
    CHECK_FALSE(store.load(QStringLiteral("S"), QStringLiteral("x#B"), &vecOut, &last, &strErr, QStringLiteral("S/x#A")));   // 20261111 ZJH 条目键已换：按旧键核对不上
    // ---- 新名字下已有清单：拒绝、两边都不动 ----
    qv::TemplateVersion vc;
    vc.strKind = QStringLiteral("train");
    REQUIRE(store.append(QStringLiteral("S"), QStringLiteral("x#C"), QStringLiteral("S/x#C"), &vc, &strErr));
    CHECK_FALSE(store.renameEntry(QStringLiteral("S"), QStringLiteral("x#B"), QStringLiteral("x#C"), QStringLiteral("S/x#C"), &strErr));
    CHECK(strErr.contains(QStringLiteral("已经有")));
    CHECK(QFile::exists(store.manifestPath(QStringLiteral("S"), QStringLiteral("x#B"))));
    REQUIRE(store.load(QStringLiteral("S"), QStringLiteral("x#C"), &vecOut, &last, &strErr, QStringLiteral("S/x#C")));
    CHECK(vecOut.size() == 1);
    // ---- 旧名字下本来没有清单：什么都不做、不凭空造新文件 ----
    CHECK(store.renameEntry(QStringLiteral("S"), QStringLiteral("nothing"), QStringLiteral("x#Z"), QStringLiteral("S/x#Z"), &strErr));
    CHECK_FALSE(QFile::exists(store.manifestPath(QStringLiteral("S"), QStringLiteral("x#Z"))));
    // ---- 只差大小写（Windows 上是同一个文件）：原地改条目键、版本不丢 ----
    qv::TemplateVersion vy;
    vy.strKind = QStringLiteral("train");
    REQUIRE(store.append(QStringLiteral("S"), QStringLiteral("y#a"), QStringLiteral("S/y#a"), &vy, &strErr));
    REQUIRE(store.renameEntry(QStringLiteral("S"), QStringLiteral("y#a"), QStringLiteral("y#A"), QStringLiteral("S/y#A"), &strErr));
    REQUIRE(store.load(QStringLiteral("S"), QStringLiteral("y#A"), &vecOut, &last, &strErr, QStringLiteral("S/y#A")));
    CHECK(vecOut.size() == 1);
    // ---- 收成 .orphan：原清单没了、收走的文件在；没清单时什么都不做；之后同名重新开始（版本号从 1 起，不继承）----
    QString strTo;
    REQUIRE(store.archiveEntry(QStringLiteral("S"), QStringLiteral("x#C"), &strErr, &strTo));
    CHECK_FALSE(QFile::exists(store.manifestPath(QStringLiteral("S"), QStringLiteral("x#C"))));
    CHECK((QFile::exists(strTo) && strTo.contains(QStringLiteral(".orphan-"))));
    QString strTo2;
    CHECK(store.archiveEntry(QStringLiteral("S"), QStringLiteral("x#C"), &strErr, &strTo2));
    CHECK(strTo2.isEmpty());
    qv::TemplateVersion vn;
    vn.strKind = QStringLiteral("train");
    REQUIRE(store.append(QStringLiteral("S"), QStringLiteral("x#C"), QStringLiteral("S/x#C"), &vn, &strErr));
    CHECK(vn.nVersion == 1);
    // ---- 名字里带路径分隔符 / 上级目录：清单文件始终落在版本库目录里（评审未证实项 12）----
    const QString strEvil = store.manifestPath(QStringLiteral("S"), QStringLiteral("../../evil"));
    const QString strVersionsDir = QDir::cleanPath(tmp.path() + QStringLiteral("/assets/S/versions"));
    CHECK(QDir::cleanPath(strEvil).startsWith(strVersionsDir + QLatin1Char('/')));
    REQUIRE(store.renameEntry(QStringLiteral("S"), QStringLiteral("x#B"), QStringLiteral("../../evil"), QStringLiteral("S/evil"), &strErr));
    CHECK(QFile::exists(strEvil));
    CHECK_FALSE(QFile::exists(tmp.path() + QStringLiteral("/evil.json")));
    CHECK_FALSE(QFile::exists(tmp.path() + QStringLiteral("/assets/evil.json")));
}

// 20261111 ZJH S3c 纯逻辑：改名查重按「净化后的文件键、不分大小写」判——只差大小写 / 净化后相同的名字落在同一个版本文件，与别的活条目碰撞就拒绝（评审 N1）
TEST_CASE("S3c renameTemplateItem: a name whose sanitised, lower-cased form equals another template's is refused (same version file); renaming itself by case is allowed") {
    qv::ToolRegistry& reg = unitRegistry();
    qv::Solution sol;
    qv::StationDef st;
    st.strName = QStringLiteral("工位");
    qv::FlowNode n = mk(QStringLiteral("多"), QStringLiteral("ShapeMatch"));
    QVector<TemplateItem> vec;   // 20261111 ZJH 「A B」、「Mark」、「C」
    for (const QString& strName : {QStringLiteral("A B"), QStringLiteral("Mark"), QStringLiteral("C")}) {
        TemplateItem it;
        it.strName = strName;
        it.strRefImage = QStringLiteral("assets/工位/多_%1.ref.png").arg(templateFileSafe(strName));
        it.roiModel = {{"r1", 1.0}, {"c1", 2.0}, {"r2", 30.0}, {"c2", 40.0}};
        vec << it;
    }
    n.params.set(keyTemplates(), serializeTemplates(vec));
    st.flow.nodes << n;
    sol.stations.push_back(st);
    const auto fnEntry = [&](int nIdx) {   // 20261111 ZJH 现取第 nIdx 份的条目
        for (const TemplateEntry& e : templateEntries(sol, reg).vecEntries) {
            if (e.nTemplate == nIdx) return e;
        }
        return TemplateEntry();
    };
    const auto fnNames = [&] {   // 20261111 ZJH 现在的名字
        QStringList lstNames;
        for (const TemplateItem& it : parseTemplates(sol.station(QStringLiteral("工位"))->flow.node(QStringLiteral("多"))->params.value(keyTemplates()).toString())) lstNames << it.strName;
        return lstNames;
    };
    QString strErr;
    // ---- 净化后相同：「A_B」落在「A B」的版本文件上 ----
    CHECK_FALSE(renameTemplateItem(&sol, reg, fnEntry(2), QStringLiteral("A_B"), &strErr));
    CHECK(strErr.contains(QStringLiteral("同一个版本文件")));
    CHECK(strErr.contains(QStringLiteral("A B")));   // 20261111 ZJH 点名撞的是谁
    CHECK(fnNames() == QStringList({QStringLiteral("A B"), QStringLiteral("Mark"), QStringLiteral("C")}));
    // ---- 只差大小写：「mark」与别人的「Mark」同一个版本文件 ----
    strErr.clear();
    CHECK_FALSE(renameTemplateItem(&sol, reg, fnEntry(2), QStringLiteral("mark"), &strErr));
    CHECK(strErr.contains(QStringLiteral("同一个版本文件")));
    CHECK(fnNames() == QStringList({QStringLiteral("A B"), QStringLiteral("Mark"), QStringLiteral("C")}));
    // ---- 自己改自己的大小写：放行（原地改清单键，见版本库用例）----
    strErr.clear();
    CHECK(renameTemplateItem(&sol, reg, fnEntry(1), QStringLiteral("mark"), &strErr));
    CHECK(fnNames() == QStringList({QStringLiteral("A B"), QStringLiteral("mark"), QStringLiteral("C")}));
    // ---- 与谁都不撞：放行 ----
    CHECK(renameTemplateItem(&sol, reg, fnEntry(2), QStringLiteral("D"), &strErr));
}

// 20261111 ZJH S3c 纯逻辑：新增模板取名跳过「盘上已有版本清单」的名字（评审 N2），也避开与活条目落在同一个版本文件的名字
TEST_CASE("S3c addTemplateItem: the new template's name skips names the caller says are taken (a leftover manifest on disk) and names that collide with a live one by file key") {
    qv::ToolRegistry& reg = unitRegistry();
    qv::Solution sol;
    qv::StationDef st;
    st.strName = QStringLiteral("工位");
    qv::FlowNode n = mk(QStringLiteral("多"), QStringLiteral("ShapeMatch"));
    QVector<TemplateItem> vec;
    TemplateItem a;
    a.strName = QStringLiteral("模板");
    a.strRefImage = QStringLiteral("assets/工位/多_模板.ref.png");
    a.roiModel = {{"r1", 1.0}, {"c1", 2.0}, {"r2", 30.0}, {"c2", 40.0}};
    vec << a;
    n.params.set(keyTemplates(), serializeTemplates(vec));
    st.flow.nodes << n;
    sol.stations.push_back(st);
    QString strErr;
    // 20261111 ZJH 「模板2」「模板3」在盘上有遗留清单：新的取「模板4」
    const int nNew = addTemplateItem(&sol, reg, QStringLiteral("工位"), QStringLiteral("多"), &strErr,
                                     [](const QString& strName) { return strName == QStringLiteral("模板2") || strName == QStringLiteral("模板3"); });
    REQUIRE_MESSAGE(nNew >= 0, strErr.toStdString());
    const QVector<TemplateItem> vecNow = parseTemplates(sol.station(QStringLiteral("工位"))->flow.node(QStringLiteral("多"))->params.value(keyTemplates()).toString());
    REQUIRE(vecNow.size() == 2);
    CHECK(vecNow[nNew].strName == QStringLiteral("模板4"));
}

// 20261111 ZJH S3c 纯逻辑：取名避开与已有名字落在同一个版本文件上的名字（净化后、不分大小写相同）
TEST_CASE("S3c uniqueName: a candidate that lands in the same version file as an existing name is skipped, a free one is kept") {
    QVector<TemplateItem> vecItems;
    TemplateItem it;
    it.strName = QStringLiteral("a_b");   // 20261111 ZJH 已有「a_b」
    vecItems << it;
    CHECK(uniqueName(vecItems, QStringLiteral("A B")) == QStringLiteral("A B2"));   // 20261111 ZJH 「A B」净化 + 小写 = 「a_b」：同一个版本文件，跳过，取「A B2」
    CHECK(uniqueName(vecItems, QStringLiteral("C")) == QStringLiteral("C"));         // 20261111 ZJH 不撞的原样用
    CHECK(uniqueName(vecItems, QStringLiteral("C"), [](const QString& strName) { return strName == QStringLiteral("C"); }) == QStringLiteral("C2"));   // 20261111 ZJH 调用方说被占的也跳过
}

// 20261111 ZJH S3c 纯逻辑：读包以 hasMask / hasClutter 为准，老包没有这两个键才退回看文件在不在；存包写这两个键、没有掩模 / 负区域时删掉文件夹里的旧文件（评审 N5）
TEST_CASE("S3c bundle mask flags: hasMask / hasClutter decide, old bundles fall back to the files, saving again removes stale mask / clutter files") {
    qv::ToolRegistry& reg = unitRegistry();
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strRecipes = tmp.path() + QStringLiteral("/recipes");
    QDir().mkpath(strRecipes + QStringLiteral("/assets/S"));
    HalconCpp::HImage img;
    QVariantMap roi;
    REQUIRE(shapeScene(QStringLiteral("cross"), 110.0, 480, 360, &img, &roi));
    img.WriteImage("png", 0, (strRecipes + QStringLiteral("/assets/S/n.ref.png")).toStdString().c_str());
    HalconCpp::HRegion hoMask;
    hoMask.GenRectangle1(10.0, 10.0, 30.0, 30.0);
    hoMask.WriteRegion((strRecipes + QStringLiteral("/assets/S/n.mask.hobj")).toStdString().c_str());
    qv::Solution sol;
    qv::StationDef st;
    st.strName = QStringLiteral("S");
    qv::FlowNode n = mk(QStringLiteral("n"), QStringLiteral("ShapeMatch"));
    n.params.set(QStringLiteral("refImage"), QStringLiteral("assets/S/n.ref.png"));
    n.params.set(QStringLiteral("maskFile"), QStringLiteral("assets/S/n.mask.hobj"));
    n.params.set(QStringLiteral("modelRoi"), roi);
    st.flow.nodes << n;
    sol.stations.push_back(st);
    const QString strDir = tmp.path() + QStringLiteral("/pkg");
    QString strErr;
    REQUIRE(exportTemplate(sol, reg, QStringLiteral("S"), QStringLiteral("n"), strDir, &strErr, strRecipes));
    const auto fnJson = [&](const QString& strPkg) {   // 20261111 ZJH 包里的 template.json
        QFile f(strPkg + QStringLiteral("/template.json"));
        return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    };
    CHECK(fnJson(strDir).value(QStringLiteral("hasMask")).toBool());
    CHECK_FALSE(fnJson(strDir).value(QStringLiteral("hasClutter")).toBool());
    CHECK(fnJson(strDir).contains(QStringLiteral("hasClutter")));   // 20261111 ZJH 键本身写了（false 也写）
    // ---- 掩模清掉再存同一个文件夹：旧 mask.hobj 删掉，读出来没有掩模 ----
    sol.stations[0].flow.node(QStringLiteral("n"))->params.set(QStringLiteral("maskFile"), QString());
    REQUIRE(exportTemplate(sol, reg, QStringLiteral("S"), QStringLiteral("n"), strDir, &strErr, strRecipes));
    CHECK_FALSE(QFile::exists(strDir + QStringLiteral("/mask.hobj")));
    BundleContent c;
    REQUIRE(readTemplateBundle(reg, QStringLiteral("ShapeMatch"), strDir, &c, &strErr));
    CHECK_FALSE(c.bHasMask);
    CHECK_FALSE(fnJson(strDir).value(QStringLiteral("hasMask")).toBool());
    // ---- 键说没有而文件还在（别的工具拷来的残留）：以键为准 ----
    hoMask.WriteRegion((strDir + QStringLiteral("/mask.hobj")).toStdString().c_str());
    BundleContent cStale;
    REQUIRE(readTemplateBundle(reg, QStringLiteral("ShapeMatch"), strDir, &cStale, &strErr));
    CHECK_FALSE(cStale.bHasMask);
    // ---- 老包（没有这两个键）：退回看文件在不在 ----
    REQUIRE(craftBundle(strDir, tmp.path() + QStringLiteral("/pkg_old"), [](QJsonObject* o) {
        o->remove(QStringLiteral("hasMask"));
        o->remove(QStringLiteral("hasClutter"));
    }));
    BundleContent cOld;
    REQUIRE(readTemplateBundle(reg, QStringLiteral("ShapeMatch"), tmp.path() + QStringLiteral("/pkg_old"), &cOld, &strErr));
    CHECK(cOld.bHasMask);   // 20261111 ZJH 文件在
    QFile::remove(tmp.path() + QStringLiteral("/pkg_old/mask.hobj"));
    BundleContent cOld2;
    REQUIRE(readTemplateBundle(reg, QStringLiteral("ShapeMatch"), tmp.path() + QStringLiteral("/pkg_old"), &cOld2, &strErr));
    CHECK_FALSE(cOld2.bHasMask);   // 20261111 ZJH 文件不在
    // ---- 键说有、文件不在：说原因，不交出半截内容 ----
    REQUIRE(craftBundle(strDir, tmp.path() + QStringLiteral("/pkg_lost"), [](QJsonObject* o) { o->insert(QStringLiteral("hasMask"), true); }));
    QFile::remove(tmp.path() + QStringLiteral("/pkg_lost/mask.hobj"));
    BundleContent cLost;
    CHECK_FALSE(readTemplateBundle(reg, QStringLiteral("ShapeMatch"), tmp.path() + QStringLiteral("/pkg_lost"), &cLost, &strErr));
    CHECK(strErr.contains(QStringLiteral("掩模")));
    CHECK_FALSE(cLost.hoRef.IsInitialized());
}

// 20261111 ZJH S3c 纯逻辑：版本库的「收走再搬回」与「清单里记的条目键」（评审 N1 / N2）
TEST_CASE("S3c TemplateVersionStore: sameManifest / entryKeyOf / restoreArchived") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    qv::TemplateVersionStore store(tmp.path(), QStringLiteral("assets"));
    QString strErr;
    qv::TemplateVersion v1;
    v1.strKind = QStringLiteral("train");
    v1.strNote = QStringLiteral("n1");
    REQUIRE(store.append(QStringLiteral("S"), QStringLiteral("x#A"), QStringLiteral("S/x#A"), &v1, &strErr));
    // ---- 条目键 ----
    QString strKey;
    CHECK(store.entryKeyOf(QStringLiteral("S"), QStringLiteral("x#A"), &strKey));
    CHECK(strKey == QStringLiteral("S/x#A"));
    CHECK_FALSE(store.entryKeyOf(QStringLiteral("S"), QStringLiteral("x#none"), &strKey));
    // ---- 是不是同一个清单文件（Windows 上只差大小写 = 同一个；名字不同 = 不同）----
    CHECK(store.sameManifest(QStringLiteral("S"), QStringLiteral("x#A"), QStringLiteral("x#A")));
    CHECK_FALSE(store.sameManifest(QStringLiteral("S"), QStringLiteral("x#A"), QStringLiteral("x#B")));
#ifdef Q_OS_WIN
    CHECK(store.sameManifest(QStringLiteral("S"), QStringLiteral("x#A"), QStringLiteral("x#a")));
#endif
    // ---- 收走再搬回：搬回后版本还在、.orphan 没了；目标被占着就拒绝 ----
    QString strTo;
    REQUIRE(store.archiveEntry(QStringLiteral("S"), QStringLiteral("x#A"), &strErr, &strTo));
    CHECK_FALSE(QFile::exists(store.manifestPath(QStringLiteral("S"), QStringLiteral("x#A"))));
    REQUIRE(store.restoreArchived(strTo, QStringLiteral("S"), QStringLiteral("x#A"), &strErr));
    CHECK(QFile::exists(store.manifestPath(QStringLiteral("S"), QStringLiteral("x#A"))));
    CHECK_FALSE(QFile::exists(strTo));
    QVector<qv::TemplateVersion> vecOut;
    QJsonObject last;
    REQUIRE(store.load(QStringLiteral("S"), QStringLiteral("x#A"), &vecOut, &last, &strErr, QStringLiteral("S/x#A")));
    CHECK(vecOut.size() == 1);
    QString strTo2;
    REQUIRE(store.archiveEntry(QStringLiteral("S"), QStringLiteral("x#A"), &strErr, &strTo2));
    qv::TemplateVersion vNew;
    vNew.strKind = QStringLiteral("train");
    REQUIRE(store.append(QStringLiteral("S"), QStringLiteral("x#A"), QStringLiteral("S/x#A"), &vNew, &strErr));   // 20261111 ZJH 目标又有清单了
    strErr.clear();
    CHECK_FALSE(store.restoreArchived(strTo2, QStringLiteral("S"), QStringLiteral("x#A"), &strErr));
    CHECK(strErr.contains(QStringLiteral("已经有")));   // 20261111 ZJH 拒绝的原因是「目标位置已有清单」（不是别的失败）
    CHECK(QFile::exists(strTo2));   // 20261111 ZJH 拒绝时收走的那份还在
    // ---- 没有收走的文件：拒绝 ----
    CHECK_FALSE(store.restoreArchived(tmp.path() + QStringLiteral("/nothing.json"), QStringLiteral("S"), QStringLiteral("x#Z"), &strErr));
}

// 20261112 ZJH S3d 纯逻辑：条目键的比较口径与 loadUnlocked 一致（Windows 不分大小写、其余分）；没记条目键的老格式清单 entryKeyOf 交回假（属主未知）（评审建议 4）
TEST_CASE("S3d sameEntryKey follows the file name rule (case-insensitive on Windows); a manifest without an entry key has an unknown owner") {
    CHECK(qv::sameEntryKey(QStringLiteral("T3/多#Mark"), QStringLiteral("T3/多#Mark")));
    CHECK_FALSE(qv::sameEntryKey(QStringLiteral("T3/多#Mark"), QStringLiteral("T3/多#Other")));
#ifdef Q_OS_WIN
    CHECK(qv::sameEntryKey(QStringLiteral("T3/多#Mark"), QStringLiteral("T3/多#mark")));
#else
    CHECK_FALSE(qv::sameEntryKey(QStringLiteral("T3/多#Mark"), QStringLiteral("T3/多#mark")));
#endif
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    qv::TemplateVersionStore store(tmp.path(), QStringLiteral("assets"));
    const QString strPath = store.manifestPath(QStringLiteral("S"), QStringLiteral("old#A"));
    QDir().mkpath(QFileInfo(strPath).absolutePath());
    {
        QFile f(strPath);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("{\"versions\":[{\"v\":1,\"t\":0,\"user\":\"x\",\"note\":\"old\",\"kind\":\"train\",\"params\":{},\"files\":[]}]}");
    }
    QString strKey;
    CHECK(QFile::exists(strPath));
    CHECK_FALSE(store.entryKeyOf(QStringLiteral("S"), QStringLiteral("old#A"), &strKey));   // 20261112 ZJH 清单在、没记条目键：属主未知
}

// 20261112 ZJH S3d 纯逻辑：单份节点收成多份时，第一份的名字也避开「盘上已有版本清单」的名字（评审建议 5）
TEST_CASE("S3d addTemplateItem on a single node: the first slot's name also skips names the caller says are taken") {
    qv::ToolRegistry& reg = unitRegistry();
    qv::Solution sol;
    qv::StationDef st;
    st.strName = QStringLiteral("工位");
    qv::FlowNode n = mk(QStringLiteral("n"), QStringLiteral("ShapeMatch"));   // 20261112 ZJH 单份节点（没有多模板清单）
    st.flow.nodes << n;
    sol.stations.push_back(st);
    QString strErr;
    const int nNew = addTemplateItem(&sol, reg, QStringLiteral("工位"), QStringLiteral("n"), &strErr,
                                     [](const QString& strName) { return strName == QStringLiteral("模板"); });
    REQUIRE_MESSAGE(nNew >= 0, strErr.toStdString());
    const QVector<TemplateItem> vecNow = parseTemplates(sol.station(QStringLiteral("工位"))->flow.node(QStringLiteral("n"))->params.value(keyTemplates()).toString());
    REQUIRE(vecNow.size() == 2);
    for (const TemplateItem& it : vecNow) CHECK(it.strName != QStringLiteral("模板"));   // 20261112 ZJH 两份都不叫「模板」（盘上留着它的清单）
    CHECK(vecNow[0].strName != vecNow[1].strName);
}

// 20261112 ZJH S3d 纯逻辑：写包中途失败时，文件夹里不能留着一份「旧 template.json + 新参考图」还能被当成功读出来的包（评审建议 3）
TEST_CASE("S3d export failing half-way leaves no bundle that readTemplateBundle accepts (template.json is removed before anything is overwritten)") {
    qv::ToolRegistry& reg = unitRegistry();
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strRecipes = tmp.path() + QStringLiteral("/recipes");
    QDir().mkpath(strRecipes + QStringLiteral("/assets/S"));
    HalconCpp::HImage img;
    QVariantMap roi;
    REQUIRE(shapeScene(QStringLiteral("cross"), 110.0, 480, 360, &img, &roi));
    img.WriteImage("png", 0, (strRecipes + QStringLiteral("/assets/S/n.ref.png")).toStdString().c_str());
    HalconCpp::HRegion hoMask;
    hoMask.GenRectangle1(10.0, 10.0, 30.0, 30.0);
    hoMask.WriteRegion((strRecipes + QStringLiteral("/assets/S/n.mask.hobj")).toStdString().c_str());
    qv::Solution sol;
    qv::StationDef st;
    st.strName = QStringLiteral("S");
    qv::FlowNode n = mk(QStringLiteral("n"), QStringLiteral("ShapeMatch"));
    n.params.set(QStringLiteral("refImage"), QStringLiteral("assets/S/n.ref.png"));
    n.params.set(QStringLiteral("modelRoi"), roi);
    st.flow.nodes << n;
    sol.stations.push_back(st);
    const QString strDir = tmp.path() + QStringLiteral("/pkg");
    QString strErr;
    REQUIRE(exportTemplate(sol, reg, QStringLiteral("S"), QStringLiteral("n"), strDir, &strErr, strRecipes));   // 20261112 ZJH 第一次存（没有掩模）：一个好包
    BundleContent cGood;
    REQUIRE(readTemplateBundle(reg, QStringLiteral("ShapeMatch"), strDir, &cGood, &strErr));
    // 20261112 ZJH 第二次存：节点有了掩模，但文件夹里 mask.hobj 的位置被一个目录占着（旧文件删不掉 → 拷掩模失败）
    QDir().mkpath(strDir + QStringLiteral("/mask.hobj"));
    sol.stations[0].flow.node(QStringLiteral("n"))->params.set(QStringLiteral("maskFile"), QStringLiteral("assets/S/n.mask.hobj"));
    CHECK_FALSE(exportTemplate(sol, reg, QStringLiteral("S"), QStringLiteral("n"), strDir, &strErr, strRecipes));
    BundleContent cHalf;
    CHECK_FALSE(readTemplateBundle(reg, QStringLiteral("ShapeMatch"), strDir, &cHalf, &strErr));   // 20261112 ZJH 半截的包不能被当成功读出
    CHECK(strErr.contains(QStringLiteral("template.json")));
}

TEST_CASE("S3d exportTemplateItem failing half-way leaves no bundle that readTemplateBundle accepts") {
    qv::ToolRegistry& reg = unitRegistry();
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strRecipes = tmp.path() + QStringLiteral("/recipes");
    QDir().mkpath(strRecipes + QStringLiteral("/assets/S"));
    HalconCpp::HImage img;
    QVariantMap roi;
    REQUIRE(shapeScene(QStringLiteral("cross"), 110.0, 480, 360, &img, &roi));
    img.WriteImage("png", 0, (strRecipes + QStringLiteral("/assets/S/a.ref.png")).toStdString().c_str());
    HalconCpp::HRegion hoMask;
    hoMask.GenRectangle1(10.0, 10.0, 30.0, 30.0);
    hoMask.WriteRegion((strRecipes + QStringLiteral("/assets/S/a.mask.hobj")).toStdString().c_str());
    TemplateItem a;
    a.strName = QStringLiteral("A");
    a.strRefImage = QStringLiteral("assets/S/a.ref.png");
    a.roiModel = roi;
    qv::Solution sol;
    qv::StationDef st;
    st.strName = QStringLiteral("S");
    qv::FlowNode n = mk(QStringLiteral("多"), QStringLiteral("ShapeMatch"));
    n.params.set(keyTemplates(), serializeTemplates(QVector<TemplateItem>{a}));
    st.flow.nodes << n;
    sol.stations.push_back(st);
    const QString strDir = tmp.path() + QStringLiteral("/pkg");
    QString strErr;
    REQUIRE(exportTemplateItem(sol, reg, QStringLiteral("S"), QStringLiteral("多"), 0, strDir, &strErr, strRecipes));
    QDir().mkpath(strDir + QStringLiteral("/mask.hobj"));
    a.strMaskFile = QStringLiteral("assets/S/a.mask.hobj");
    sol.stations[0].flow.node(QStringLiteral("多"))->params.set(keyTemplates(), serializeTemplates(QVector<TemplateItem>{a}));
    CHECK_FALSE(exportTemplateItem(sol, reg, QStringLiteral("S"), QStringLiteral("多"), 0, strDir, &strErr, strRecipes));
    BundleContent cHalf;
    CHECK_FALSE(readTemplateBundle(reg, QStringLiteral("ShapeMatch"), strDir, &cHalf, &strErr));
}
