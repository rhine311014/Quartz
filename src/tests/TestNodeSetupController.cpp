// 20260909 ZJH U1-d Task 4：NodeSetupController（训练链 / 掩模-负区域会话 / 检视 / ROI 收放）的纯逻辑用例。
// 视图依赖走 ISetupView 假实现（FakeSetupView，记录调用序列），控制器与假视图都不碰任何 QWidget——本测试
// 进程只有 QCoreApplication（见 TestMain.cpp），构造部件会直接断言退出。
//
// 20260909 ZJH 为什么要把 Paths::setRoot 换到临时目录：训练链写的是 `<root>/recipes/assets/<工位>/<节点>.ref.png`，
// 不换根就会往真实构建目录里写文件、污染下一次冒烟与手工验收。用完必须还原（RootGuard 析构里 setRoot("")），
// 否则 Paths 是**进程级**单例，后面跑到的用例（TestClockPaths / 无头测试）会拿着一个已经被删掉的临时目录当根
#include <doctest/doctest.h>

#include "BvTemplateEdit.h"     // 20261007 ZJH P2-5a 评审 M2：按品种编辑模板的逻辑层（拷品种）
#include "BvTemplateWiring.h"   // 20261007 ZJH P2-5a 评审 M2：组合根钩子
#include "ISetupView.h"
#include "NodeSetupController.h"
#include "Paths.h"
#include "PluginHost.h"
#include "RegionEditSession.h"
#include "Solution.h"
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QCryptographicHash>   // 20261007 ZJH P2-5a 评审 M2：训练图文件内容的摘要
#include <QFile>
#include <QFileInfo>            // 20261007 ZJH P2-5a 复审 Minor 6：资产目录
#include <QJsonDocument>        // 20261007 ZJH P2-5a 评审 M2：品种模板文本
#include <QJsonObject>          // 20261007 ZJH P2-5a 评审 M2：品种模板
#include <QImage>   // 20260917 ZJH 画区域即训练：读回参考图像素判"这次到底有没有重写"
#include <QStringList>
#include <QTemporaryDir>
#include <QDir>                 // 20261007 ZJH P2-5a 评审 M2：核资产目录里不留临时文件
#include <QRegularExpression>   // 20261007 ZJH P2-5a 评审 M2：按内容命名的文件名
#include <QVariantMap>
#include <QVector>

using namespace quartz;
using namespace quartz::ui;
using namespace quartz::vision;

namespace {

// 20260909 ZJH 文件级 static：同 TestViewGeometry.cpp 顶部那条注释的理由——局部 QTemporaryDir 在用例函数体
// 结束时就把目录从磁盘删了，而 Paths 的根是进程级状态；让目录活到整个测试进程退出，两者的生命期才对得上
static QTemporaryDir s_tmpRootDir;

// 20260909 ZJH 进出用例时成对切换 Paths 根：构造切到临时目录，析构还原成默认（传空串 = 恢复默认，见 Paths.h）。
// 用 RAII 而不是在用例末尾写一行还原——doctest 的 REQUIRE 失败会直接抛出跳过后续语句，写在末尾的还原会被跳过
struct RootGuard {
    RootGuard() { foundation::Paths::setRoot(s_tmpRootDir.path()); }
    ~RootGuard() { foundation::Paths::setRoot(QString()); }
};

// 20260909 ZJH 算子注册表：插件目录**显式**用 applicationDirPath()+"/plugins/tools"，不能用 Paths::pluginsTools()——
// 后者跟着上面被换掉的根走，临时目录里没有插件 DLL，registry 会是空的，setParam 的规格校验一律失败
ToolRegistry& reg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}

// 20260909 ZJH 读方案里某个节点的参数，与控制器 nodeParam 走的是同一条路径（直接读 Solution），
// 用例据此断言"落进方案的到底是什么"，不经控制器自己的读接口——被测对象不该同时充当断言的量具
QVariant paramOf(const Solution& sol, const QString& strNode, const QString& strKey) {
    const StationDef* pStation = sol.station(QStringLiteral("工位1"));
    if (!pStation) return QVariant();
    const FlowNode* pNode = pStation->flow.node(strNode);
    if (!pNode) return QVariant();
    return pNode->params.value(strKey);
}

// 20260909 ZJH 假视图：把 ISetupView 的每一次调用按发生顺序记进 m_lstCalls，用例对"调用序列"下断言而不是
// 对某个内部标志位——控制器的契约就是"对视图按什么顺序发了哪些指令"，序列才是可观察的行为
class FakeSetupView : public ISetupView {
public:
    QStringList m_lstCalls;          // 调用流水，形如 "beginRoiEdit(rect1)"
    QString     m_strShape = QStringLiteral("rect1");   // regionShape() 返回值：模拟区域编辑条上的形状下拉
    int         m_nVertices = 4;                        // regionVertexCount() 返回值
    int         m_nBrush = 30;                          // 20260921 ZJH regionBrushSize() 返回值（自由路径的画笔直径）
    bool        m_bFrozen = false;                      // frozen() 的支撑变量，由 setFrozen 改写
    bool        m_bRoiEditing = false;                  // roiEditing() 的支撑变量，由 begin/endRoiEdit 改写
    bool        m_bRoiButtons = false;                  // 确定/取消是否可见
    QString     m_strLastInfo;                          // 最近一次 setRegionInfo 的文本
    int         m_nLastBarMode = -1;                    // 最近一次 setRegionBarMode 的模式
    // 20260909 ZJH 修复轮 1（I1）：假视图要能像真 HalconView 那样"在 endRoiEdit 内部同步回调控制器"，
    // 故持一个回指针（用例构造完控制器后 setController）。不持所有权，生命期由用例保证（两者都是栈对象）
    NodeSetupController* m_pCtl = nullptr;
    QVariantMap m_roiOnAccept;                          // beginRoiEdit 传进来的 roi，「确定」时原样回吐

    // 20260909 ZJH 工作图：64×48 的常值灰度图。训练链要把它 WriteImage 成参考图，必须是一张真能落盘的 HALCON 图
    double      m_dGrayOffset = 0.0;                    // 20261007 ZJH P2-5a 评审 M2：工作图整体加的灰度（换一张内容不同的图；缺省 0 = 原来那张）
    HalconCpp::HImage workingImage() const override {
        HalconCpp::HImage img;
        img.GenImageConst("byte", 64, 48);
        if (m_dGrayOffset != 0.0) return img.ScaleImage(1.0, m_dGrayOffset);   // 20261007 ZJH 内容不同的一张（常值 = 偏移量）
        return img;
    }
    void beginStaticImage(const HalconCpp::HImage&) override { m_lstCalls << QStringLiteral("beginStaticImage"); }
    void endStaticImage() override { m_lstCalls << QStringLiteral("endStaticImage"); }
    void pushStaticImage(const HalconCpp::HImage&) override { m_lstCalls << QStringLiteral("pushStaticImage"); }
    void popStaticImage() override { m_lstCalls << QStringLiteral("popStaticImage"); }
    void setStaticOverlays(const QVector<abi::OverlayItem>& vec) override {
        m_lstCalls << QStringLiteral("setStaticOverlays(%1)").arg(vec.size());
    }
    void setEditRegion(const HalconCpp::HRegion&, const QString&) override { m_lstCalls << QStringLiteral("setEditRegion"); }
    void clearEditRegion() override { m_lstCalls << QStringLiteral("clearEditRegion"); }
    void beginRoiEdit(const QString& strShape, const QVariantMap& roi) override {
        m_lstCalls << QStringLiteral("beginRoiEdit(%1)").arg(strShape);
        m_bRoiEditing = true;   // 真 HalconView 成功挂上 drawing object 之后 roiEditing() 就为真，这里同款
        m_roiOnAccept = roi;    // 「确定」时原样回吐（真视图回吐的是用户拖完手柄的实际参数，形状与键名相同）
    }
    // 20260909 ZJH 修复轮 1（I1）：次序必须与真 HalconView::endRoiEdit（先 emit
    // roiEdited/roiEditCancelled，函数末尾才 `m_bRoiEditing = false`）**逐句一致**。原实现当场先清标志再由用例
    // 手动调控制器，等于让控制器在"已经不在编辑态"的世界里收尾——真 GUI 里直连槽是同步执行的，槽体内
    // roiEditing() 仍为真。这一处次序反了，就把 C1（finishRoiUi 末尾 `sessionActive()` 恒真、
    // sessionStateChanged 发出 true、宿主的 I3 出口永不成立）整个掩盖掉
    void endRoiEdit(bool bAccept) override {
        m_lstCalls << QStringLiteral("endRoiEdit(%1)").arg(bAccept ? 1 : 0);
        if (m_pCtl) {   // 标志仍为真：控制器的收尾逻辑此刻看到的与真 GUI 一致
            if (bAccept) m_pCtl->onRoiEdited(m_roiOnAccept);
            else         m_pCtl->onRoiEditCancelled();
        }
        m_bRoiEditing = false;
    }
    bool roiEditing() const override { return m_bRoiEditing; }
    void setRegionBarMode(int nMode, const QString&) override {
        m_lstCalls << QStringLiteral("setRegionBarMode(%1)").arg(nMode);
        m_nLastBarMode = nMode;
    }
    void setRegionInfo(const QString& strText) override {
        m_lstCalls << QStringLiteral("setRegionInfo");
        m_strLastInfo = strText;
    }
    QString regionShape() const override { return m_strShape; }
    int     regionVertexCount() const override { return m_nVertices; }
    int     regionBrushSize() const override { return m_nBrush; }
    void setRoiButtonsVisible(bool bVisible) override {
        m_lstCalls << QStringLiteral("setRoiButtonsVisible(%1)").arg(bVisible ? 1 : 0);
        m_bRoiButtons = bVisible;
    }
    void setFrozen(bool bFrozen) override {
        m_lstCalls << QStringLiteral("setFrozen(%1)").arg(bFrozen ? 1 : 0);
        m_bFrozen = bFrozen;
    }
    bool frozen() const override { return m_bFrozen; }

    void setController(NodeSetupController* pCtl) { m_pCtl = pCtl; }   // 用例构造完控制器后接上这根回指
};

// 20260909 ZJH 方案取构建目录里那份 default.json（含 工位1/形状匹配 这个 ShapeMatch 节点）——手工拼一份方案
// 也行，但那样断言的就不是"产品真正会加载的那份配方"了；节点名/类型对不上时用例会当场 REQUIRE 失败，
// 比在别处静默走样好查
bool loadDefaultSolution(Solution* pOut) {
    QString strErr;
    // 20260921 ZJH 取**仓库里那份原件**，不取 exe 旁的。exe 旁的 recipes/ 同时担着"种子"与
    // "用户在界面里配好的现场版"两个角色（见 cmake/QuartzSeedRecipes.cmake 的头注）——
    // 用户 09-20 在软件里给工位加了节点，本文件的用例当场全红而代码一个字没改。
    // 一个"用户本来就该编辑的文件"不能当测试基准
    return pOut->load(QStringLiteral(QUARTZ_REPO_RECIPES) + QStringLiteral("/default.json"), &strErr);
}

}   // namespace

TEST_CASE("NodeSetupController: 训练链落盘、refImage 存相对路径、trainRequest 逐次递增") {
    RootGuard guard;
    Solution sol;
    REQUIRE(loadDefaultSolution(&sol));
    REQUIRE(sol.station(QStringLiteral("工位1")) != nullptr);
    REQUIRE(sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配")) != nullptr);

    FakeSetupView view;
    NodeSetupController ctl(sol, reg(), view);
    view.setController(&ctl);
    QStringList lstHints;
    ctl.setHooks(nullptr, nullptr, [&lstHints](const QString& strText, bool) { lstHints << strText; });
    ctl.setTarget(QStringLiteral("工位1"), QStringLiteral("形状匹配"));

    QString strErr, strRefPath;
    REQUIRE(ctl.trainCurrentNode(&strErr, &strRefPath));
    // 参考图真的写到了磁盘上，且回传的是绝对路径（弹框里要点名到文件）
    CHECK(QFile::exists(strRefPath));
    CHECK(strRefPath.startsWith(foundation::Paths::recipes()));
    // 方案里存的必须是**相对 recipes** 的那种路径（方案要能整机搬走），键名与目录布局逐字不变
    CHECK(paramOf(sol, QStringLiteral("形状匹配"), QStringLiteral("refImage")).toString()
          == QStringLiteral("assets/工位1/形状匹配.ref.png"));
    // trainRequest：default.json 里没有这个键（缺省 0）→ 第一次训练变 1
    CHECK(paramOf(sol, QStringLiteral("形状匹配"), QStringLiteral("trainRequest")).toLongLong() == 1);
    CHECK_FALSE(lstHints.isEmpty());   // 提示区说了一句"已提交训练请求…"

    // 再训一次：计数继续 +1（读旧值 +1 提交，不是每次都写 1）
    REQUIRE(ctl.trainCurrentNode(&strErr, &strRefPath));
    CHECK(paramOf(sol, QStringLiteral("形状匹配"), QStringLiteral("trainRequest")).toLongLong() == 2);
}

TEST_CASE("NodeSetupController: 掩模会话新图形→取消的调用序列与 fnLock 成对") {
    RootGuard guard;
    Solution sol;
    REQUIRE(loadDefaultSolution(&sol));

    FakeSetupView view;
    NodeSetupController ctl(sol, reg(), view);
    view.setController(&ctl);
    QList<bool> lstLock;
    // 20260909 ZJH 修复轮 1（C1 回归）：宿主靠 sessionStateChanged 的**收尾那一次**退出本地结果态（Task 3 I3），
    // 收尾时它必须是 false。记下整条序列，用例末尾断言最后一个值
    QList<bool> lstSession;
    QObject::connect(&ctl, &NodeSetupController::sessionStateChanged, &ctl, [&lstSession](bool bActive) { lstSession << bActive; });
    ctl.setHooks([&lstLock](bool bLock) { lstLock << bLock; }, nullptr, nullptr);
    ctl.setTarget(QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    // 会话必须画在参考图上：先训练一次把 refImage 写出来，否则 beginRegionSession 会走弹框拒绝那一支
    QString strErr, strRefPath;
    REQUIRE(ctl.trainCurrentNode(&strErr, &strRefPath));

    view.m_lstCalls.clear();
    REQUIRE(ctl.beginRegionSession(RegionEditSession::Kind::Mask));
    CHECK(ctl.sessionActive());
    // 20260921 ZJH 必须是 push 不是 begin：会话叠在宿主工作图之上，见下面 endRegionSession 那条的说明
    CHECK(view.m_lstCalls.contains(QStringLiteral("pushStaticImage")));
    CHECK_FALSE(view.m_lstCalls.contains(QStringLiteral("beginStaticImage")));
    CHECK(view.m_lstCalls.contains(QStringLiteral("setFrozen(1)")));       // enterRoiUi 自动冻结
    CHECK(view.m_nLastBarMode == SetupRegionBar::Edit);                     // 区域编辑条切到 Edit
    CHECK(lstLock == QList<bool>{true});                                    // 锁画布/禁工位下拉：进来一次

    view.m_lstCalls.clear();
    ctl.onRegionNewShape();
    CHECK(view.m_lstCalls.contains(QStringLiteral("beginRoiEdit(rect1)")));   // 形状取自区域条的形状下拉
    CHECK(view.roiEditing());

    view.m_lstCalls.clear();
    ctl.onRegionCancel();
    CHECK_FALSE(ctl.sessionActive());
    CHECK(view.m_lstCalls.contains(QStringLiteral("endRoiEdit(0)")));         // 没加入的那一笔丢弃
    // 20260921 ZJH **这一条是黑屏那个 bug 的回归闸**（用户 09-21「又卡这了」）。
    // 会话结束时必须 popStaticImage（弹回宿主的工作图），不能 endStaticImage——后者的语义是
    // "退出静态图模式、回落实况帧"，而节点设置窗里工位没在跑、实况帧是空的，于是预览全黑，
    // 且宿主不会重铺（它以为自己那张还在），黑到关窗为止
    CHECK(view.m_lstCalls.contains(QStringLiteral("popStaticImage")));
    CHECK_FALSE(view.m_lstCalls.contains(QStringLiteral("endStaticImage")));
    CHECK(view.m_lstCalls.contains(QStringLiteral("clearEditRegion")));
    CHECK(view.m_nLastBarMode == SetupRegionBar::Hidden);                     // 区域条收回去
    CHECK(view.m_lstCalls.contains(QStringLiteral("setFrozen(0)")));          // 本流程加的冻结还回去
    CHECK(lstLock == QList<bool>({true, false}));                             // 成对：进来 true，收尾 false
    REQUIRE_FALSE(lstSession.isEmpty());
    CHECK(lstSession.first() == true);    // 开工时通知宿主"图上交互开始了"
    CHECK(lstSession.last() == false);    // 收尾时必须是 false——宿主的本地结果态出口就挂在这一次上
}

TEST_CASE("NodeSetupController: ROI 请求→冻结/按钮现身→确定经 fnApplyRoi 提交；会话期不走这条路") {
    RootGuard guard;
    Solution sol;
    REQUIRE(loadDefaultSolution(&sol));

    FakeSetupView view;
    NodeSetupController ctl(sol, reg(), view);
    view.setController(&ctl);
    QList<bool> lstSession;
    QObject::connect(&ctl, &NodeSetupController::sessionStateChanged, &ctl, [&lstSession](bool bActive) { lstSession << bActive; });
    struct AppliedRoi { QString strStation, strNode, strKey; QVariantMap roi; };
    QVector<AppliedRoi> vecApplied;
    ctl.setHooks(nullptr,
                 [&vecApplied](const QString& strStation, const QString& strNode, const QString& strKey, const QVariantMap& roi) {
                     vecApplied.push_back(AppliedRoi{strStation, strNode, strKey, roi});
                 },
                 nullptr);
    ctl.setTarget(QStringLiteral("工位1"), QStringLiteral("形状匹配"));

    const QVariantMap roi{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 12.0},
                          {QStringLiteral("r2"), 40.0}, {QStringLiteral("c2"), 44.0}};
    ctl.onRoiEditRequested(QStringLiteral("modelRoi"), QStringLiteral("rect1"), roi);
    CHECK(view.m_lstCalls.contains(QStringLiteral("beginRoiEdit(rect1)")));
    CHECK(view.frozen());                 // 在动的图上画不准，进编辑态自动冻结
    CHECK(view.m_bRoiButtons);            // 确定/取消现身
    CHECK(ctl.sessionActive());           // ROI 编辑也算"进行中"，宿主据此挡住别的按钮

    // 20260909 ZJH 修复轮 1（I1）：用户点「确定」= 一次 endRoiEdit(true)，roiEdited 的回调由假视图在**清标志
    // 之前**同步发出（与真 HalconView::endRoiEdit 同序），用例不再自己补调 ctl.onRoiEdited
    view.endRoiEdit(true);
    REQUIRE(vecApplied.size() == 1);
    CHECK(vecApplied.at(0).strKey == QStringLiteral("modelRoi"));
    CHECK(vecApplied.at(0).strStation == QStringLiteral("工位1"));   // 按**发起时钉住**的工位/节点提交
    CHECK(vecApplied.at(0).strNode == QStringLiteral("形状匹配"));
    CHECK(vecApplied.at(0).roi == roi);
    CHECK_FALSE(view.m_bRoiButtons);      // 收尾：确定/取消收起
    CHECK_FALSE(view.frozen());           // 本流程加的冻结还回去
    CHECK_FALSE(ctl.sessionActive());
    // 20260909 ZJH 修复轮 1（C1 回归）：收尾这一次必须是 false。真 HalconView 在 emit roiEdited 时
    // m_bRoiEditing 还没清，控制器若在 finishRoiUi 末尾拿 sessionActive() 当实参，发出去的会是 true，
    // 宿主 `if (!bActive && m_bLocalResult && !frozen())` 永不成立 → Task 3 的 I3（解冻出口统一）整条回退
    REQUIRE_FALSE(lstSession.isEmpty());
    CHECK(lstSession.first() == true);
    CHECK(lstSession.last() == false);

    // 会话期的「确定」是「加入一笔」，绝不能走 fnApplyRoi（那会把一笔候选图形当成 ROI 参数提交进配方）
    QString strErr, strRefPath;
    REQUIRE(ctl.trainCurrentNode(&strErr, &strRefPath));
    REQUIRE(ctl.beginRegionSession(RegionEditSession::Kind::Mask));
    ctl.onRegionNewShape();
    const qsizetype nBefore = vecApplied.size();   // 20260929 ZJH 结束编辑前已提交的参数次数
    view.endRoiEdit(true);                        // 假视图在清标志前同步回调 onRoiEdited（同真视图）
    CHECK(vecApplied.size() == nBefore);          // 没有新的参数提交
    CHECK(view.m_strLastInfo.contains(QStringLiteral("已加入")));   // 走的是会话分支：累计笔数
    ctl.onRegionCancel();
    CHECK_FALSE(ctl.sessionActive());
    CHECK(lstSession.last() == false);            // 区域会话收尾同样必须是 false
}

// 20260917 ZJH 「画区域即训练」（用户 09-17 对照基恩士：画完搜索对象就出轮廓）。断言的是控制器在提交 ROI **之前**做了什么：
// fnApplyRoi 被调那一刻方案里的 refImage 已经指向新写的参考图；图幅相同的第二次不重写；清空 refImage 后第三次又会写
TEST_CASE("NodeSetupController 09-17: 画区域即训练——参考图图幅不同/未设时先把当前工作图存成参考图再提交 ROI，图幅相同不动它") {
    RootGuard guard;
    Solution sol;
    REQUIRE(loadDefaultSolution(&sol));
    REQUIRE(sol.station(QStringLiteral("工位1")) != nullptr);
    REQUIRE(sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配")) != nullptr);

    FakeSetupView view;
    NodeSetupController ctl(sol, reg(), view);
    view.setController(&ctl);
    QStringList lstApplied;      // fnApplyRoi 收到的键，按次序
    QStringList lstRefAtApply;   // 每次提交 ROI 那一刻方案里的 refImage
    ctl.setHooks(nullptr,
                 [&](const QString&, const QString& strNode, const QString& strKey, const QVariantMap& roi) {
                     lstApplied << strKey;
                     lstRefAtApply << paramOf(sol, strNode, QStringLiteral("refImage")).toString();
                     CHECK(roi.contains(QStringLiteral("r1")));
                 },
                 [](const QString&, bool) {});
    ctl.setTarget(QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    const QVariantMap roi{{"r1", 10.0}, {"c1", 10.0}, {"r2", 40.0}, {"c2", 50.0}};
    const QString strRefRel = QStringLiteral("assets/工位1/形状匹配.ref.png");
    const QString strRefAbs = foundation::Paths::recipes() + QStringLiteral("/") + strRefRel;

    // ① default.json 的参考图是 640×512 的示例图，假视图的工作图是 64×48：图幅不同 → 提交 ROI 前先把工作图存成参考图
    ctl.onRoiEditRequested(QStringLiteral("modelRoi"), QStringLiteral("rect1"), roi);
    REQUIRE(view.roiEditing());
    view.endRoiEdit(true);
    REQUIRE(lstApplied.size() == 1);
    CHECK(lstApplied[0] == QStringLiteral("modelRoi"));
    CHECK(lstRefAtApply[0] == strRefRel);          // 提交 ROI 那一刻 refImage 已经换成新参考图（先参考图后区域）
    REQUIRE(QFile::exists(strRefAbs));
    {
        const QImage img(strRefAbs);
        CHECK(img.width() == 64);
        CHECK(img.height() == 48);
    }
    // 不递增训练计数：refImage 变了算子自己按"建模输入已改"重训，再叠一次 trainRequest 就是三次训练
    CHECK(paramOf(sol, QStringLiteral("形状匹配"), QStringLiteral("trainRequest")).toLongLong() == 0);

    // ② 参考图已是 64×48、与工作图同幅：第二次画区域不动它。先把盘上那张改成全 77 的同幅图当"金样"，提交后仍是 77
    {
        HalconCpp::HImage gold;
        gold.GenImageConst("byte", 64, 48);
        gold = gold.ScaleImage(0.0, 77.0);
        gold.WriteImage("png", 0, strRefAbs.toStdString().c_str());
    }
    ctl.onRoiEditRequested(QStringLiteral("modelRoi"), QStringLiteral("rect1"), roi);
    view.endRoiEdit(true);
    REQUIRE(lstApplied.size() == 2);
    CHECK(QImage(strRefAbs).pixelColor(0, 0).red() == 77);   // 金样没被顺手换掉

    // ③ refImage 清空（未设）：第三次画区域又会把工作图（全 0）存进去
    {
        QString strErr;
        QStringList lstFixes;
        REQUIRE(sol.setParam(QStringLiteral("工位1"), QStringLiteral("形状匹配"), QStringLiteral("refImage"), QString(), reg(), &strErr, &lstFixes));
    }
    ctl.onRoiEditRequested(QStringLiteral("modelRoi"), QStringLiteral("rect1"), roi);
    view.endRoiEdit(true);
    REQUIRE(lstApplied.size() == 3);
    CHECK(lstRefAtApply[2] == strRefRel);
    CHECK(QImage(strRefAbs).pixelColor(0, 0).red() == 0);

    // ④ 不是模型区域的 ROI 键（比如卡尺的 measureRoi）不碰参考图：换个目标节点提交，refImage 那一行一个字不动
    // （本方案里「卡尺」的量测框键名以规格为准，这里只验证"非 modelRoi 键不触发"这一条：用同一节点的 searchRoi）
    {
        HalconCpp::HImage gold;
        gold.GenImageConst("byte", 64, 48);
        gold = gold.ScaleImage(0.0, 33.0);
        gold.WriteImage("png", 0, strRefAbs.toStdString().c_str());
    }
    ctl.onRoiEditRequested(QStringLiteral("searchRoi"), QStringLiteral("rect1"), roi);
    view.endRoiEdit(true);
    REQUIRE(lstApplied.size() == 4);
    CHECK(lstApplied[3] == QStringLiteral("searchRoi"));
    CHECK(QImage(strRefAbs).pixelColor(0, 0).red() == 33);
}

// 20260922 ZJH **训练时存进去的那张图，要能原样读回来当工作图**（用户 09-22：
// 「加载进来不显示图像，应该显示图像才对」「存模板的时候图像也要保存」）。
//
// 用户看到的现象：模型建好了、状态行写着「已建好，参考图 assets/工位1/轮廓匹配.ref.png」、
// 右下角模板缩略图也画出来了，**预览却是黑的加一行红字「无工作图」**——最容易让人以为东西丢了。
// 实际图一直都在，只是打开窗口那条路从来没人去读它。
//
// 窗口本体是 QWidget 测不了，但**这条往返是控制器的事**，能完整跑起来。
// 判据要钉的是「读回来的是整张图、且与训练时那张逐像素相同」——只检查"读到了一张图"是不够的：
// 如果哪天有人把写出去的改成模型区裁剪，那条断言照样绿，而用户打开看到的会是一小块
TEST_CASE("NodeSetupController 09-22: 参考图存的是整张工作图，能原样读回来当工作图") {
    RootGuard guard;
    Solution sol;
    REQUIRE(loadDefaultSolution(&sol));
    REQUIRE(sol.station(QStringLiteral("工位1")) != nullptr);

    FakeSetupView view;
    NodeSetupController ctl(sol, reg(), view);
    view.setController(&ctl);
    ctl.setTarget(QStringLiteral("工位1"), QStringLiteral("形状匹配"));

    // 训练：把当前工作图整张写成参考图
    QString strErr, strRefPath;
    REQUIRE(ctl.trainCurrentNode(&strErr, &strRefPath));
    REQUIRE(QFile::exists(strRefPath));

    const HalconCpp::HImage hoWork = view.workingImage();
    REQUIRE(hoWork.IsInitialized());
    HalconCpp::HTuple htW0, htH0;
    hoWork.GetImageSize(&htW0, &htH0);

    // 读回来
    HalconCpp::HImage hoBack;
    REQUIRE_MESSAGE(ctl.loadRefImage(QStringLiteral("工位1"), QStringLiteral("形状匹配"), &hoBack, &strErr),
                    strErr.toStdString());
    REQUIRE(hoBack.IsInitialized());

    SUBCASE("① 图幅与训练时那张一模一样——不是模型区的裁剪") {
        HalconCpp::HTuple htW1, htH1;
        hoBack.GetImageSize(&htW1, &htH1);
        CHECK(htW1[0].I() == htW0[0].I());
        CHECK(htH1[0].I() == htH0[0].I());
    }

    SUBCASE("② 像素也一样——PNG 是无损的，差一个像素就说明写的时候动过手脚") {
        // 逐像素比：两张图相减，最大绝对差必须是 0
        const HalconCpp::HImage hoDiff = hoWork.AbsDiffImage(hoBack, 1.0);
        HalconCpp::HTuple htMin, htMax, htRange;
        HalconCpp::MinMaxGray(hoDiff, hoDiff, 0, &htMin, &htMax, &htRange);
        CHECK(htMax[0].D() == doctest::Approx(0.0));
    }

    SUBCASE("③ 没训练过的节点：礼貌失败，不是崩也不是给一张空图") {
        // 这是最常见的一种正常状态（新加的节点），调用方据此显示「无工作图」的红字
        HalconCpp::HImage hoNone;
        QString strWhy;
        CHECK_FALSE(ctl.loadRefImage(QStringLiteral("工位1"), QStringLiteral("图像源"), &hoNone, &strWhy));
        CHECK_FALSE(strWhy.isEmpty());
    }

    SUBCASE("④ 参考图文件被删掉：也要礼貌失败并点名是哪个文件") {
        REQUIRE(QFile::remove(strRefPath));
        HalconCpp::HImage hoGone;
        QString strWhy;
        CHECK_FALSE(ctl.loadRefImage(QStringLiteral("工位1"), QStringLiteral("形状匹配"), &hoGone, &strWhy));
        CHECK(strWhy.contains(QStringLiteral("形状匹配")));   // 说得出是哪个节点的图没了
    }
}

// 20260930 ZJH 主界面就地改掩模（用户 09-30「后面都用这种模式」）顺带照出的老缺陷：多模板时掩模 / 负区域文件名
// 不带模板名，两份模板的掩模写进同一个 `<节点>.mask.hobj`——改第二份的掩模把第一份的文件盖掉，第一份在清单里
// 仍指着它，下一轮重训就按别人的掩模建模。参考图早就按模板名各存各的（setCurrentTemplate），掩模要同一口径
TEST_CASE("NodeSetupController 09-30: 掩模文件名跟当前模板走——单模板逐字不变，多模板各存各的") {
    RootGuard guard;
    Solution sol;
    REQUIRE(loadDefaultSolution(&sol));

    FakeSetupView view;
    NodeSetupController ctl(sol, reg(), view);
    view.setController(&ctl);
    ctl.setTarget(QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    QString strErr, strRefPath;   // 训练的错误原因 / 参考图绝对路径
    REQUIRE(ctl.trainCurrentNode(&strErr, &strRefPath));   // 掩模画在参考图上：先有参考图

    // 画一笔矩形并「完成」：新图形（取区域条上的 rect1）→ 加入 → 完成
    auto drawOneMask = [&ctl]() {
        REQUIRE(ctl.beginRegionSession(RegionEditSession::Kind::Mask));
        ctl.onRegionNewShape();
        ctl.onRegionAdd();
        ctl.onRegionFinish();
        CHECK_FALSE(ctl.sessionActive());
    };

    // 单模板（缺省）：文件名一个字都不变，现场已有的 `<节点>.mask.hobj` 不失联
    drawOneMask();
    CHECK(paramOf(sol, QStringLiteral("形状匹配"), QStringLiteral("maskFile")).toString()
          == QStringLiteral("assets/工位1/形状匹配.mask.hobj"));

    // 多模板：当前是「模板2」——掩模带上模板名，不再盖掉上面那份
    ctl.setCurrentTemplate(QStringLiteral("模板2"));
    drawOneMask();
    CHECK(paramOf(sol, QStringLiteral("形状匹配"), QStringLiteral("maskFile")).toString()
          == QStringLiteral("assets/工位1/形状匹配.模板2.mask.hobj"));
    CHECK(QFile::exists(foundation::Paths::recipes() + QStringLiteral("/assets/工位1/形状匹配.模板2.mask.hobj")));
    CHECK(QFile::exists(foundation::Paths::recipes() + QStringLiteral("/assets/工位1/形状匹配.mask.hobj")));   // 第一份那个还在
}

TEST_CASE("NodeSetupController P2-5a: BV 粗定位按品种的节点，训练图文件名按 editSlot 带「品种 + 槽」（p1c2）再接内容摘要（评审 M2 订正：按内容命名、"
          "同内容同名、不同内容不同名、不留临时文件）；不分品种的 BV 节点老文件名照旧") {
    RootGuard guard;
    Solution sol;                                                                        // 20261007 ZJH 内存方案
    StationDef st;                                                                       // 20261007 ZJH 工位1
    st.strName = QStringLiteral("工位1");
    FlowNode node;                                                                       // 20261007 ZJH BV 粗定位节点
    node.strName = QStringLiteral("粗定位");
    node.strType = QStringLiteral("BvRoughLocate");
    node.params.set(QStringLiteral("products"), QStringLiteral("{\"0\":{\"mode\":\"region\"},\"1\":{\"mode\":\"region\"}}"));   // 20261007 ZJH 按品种
    node.params.set(QStringLiteral("editSlot"), QStringLiteral("1/2"));                  // 20261007 ZJH 正在编辑品种下标 1 的候补 2
    st.flow.nodes.push_back(node);
    sol.stations.push_back(st);
    FakeSetupView view;                                                                  // 20261007 ZJH 假视图（64×48 工作图）
    NodeSetupController ctl(sol, reg(), view);
    view.setController(&ctl);
    ctl.setTarget(QStringLiteral("工位1"), QStringLiteral("粗定位"));
    QString strErr, strRefPath;                                                          // 20261007 ZJH 原因 / 绝对路径
    REQUIRE_MESSAGE(ctl.trainCurrentNode(&strErr, &strRefPath), strErr.toStdString());
    // 20261007 ZJH 订正（评审 M2）：文件名在「品种 + 槽」之后再接内容摘要（MD5 前 12 位）——按内容命名、从不原地覆盖
    const QRegularExpression reP1c2(QStringLiteral("^assets/工位1/粗定位\\.p1c2_[0-9a-f]{12}\\.ref\\.png$"));   // 20261007 ZJH 期望的名字
    CHECK(reP1c2.match(paramOf(sol, QStringLiteral("粗定位"), QStringLiteral("refImage")).toString()).hasMatch());
    CHECK(QFile::exists(strRefPath));                                                    // 20261007 ZJH 正式文件在（临时文件已改名过去）
    // 20261007 ZJH 没记过 editSlot：不带品种槽片段、只有内容摘要；同一张图训两次 = 同一个文件（内容寻址），换一张图 = 换一个文件
    REQUIRE(sol.setParam(QStringLiteral("工位1"), QStringLiteral("粗定位"), QStringLiteral("editSlot"), QString(), reg(), &strErr));
    REQUIRE(ctl.trainCurrentNode(&strErr, &strRefPath));
    const QString strA = paramOf(sol, QStringLiteral("粗定位"), QStringLiteral("refImage")).toString();   // 20261007 ZJH 第一次
    REQUIRE(ctl.trainCurrentNode(&strErr, &strRefPath));
    const QString strB = paramOf(sol, QStringLiteral("粗定位"), QStringLiteral("refImage")).toString();   // 20261007 ZJH 同一张图第二次
    view.m_dGrayOffset = 33.0;                                                           // 20261007 ZJH 换一张内容不同的图
    REQUIRE(ctl.trainCurrentNode(&strErr, &strRefPath));
    const QString strC = paramOf(sol, QStringLiteral("粗定位"), QStringLiteral("refImage")).toString();   // 20261007 ZJH 不同内容
    view.m_dGrayOffset = 0.0;                                                            // 20261007 ZJH 换回来
    CHECK(QRegularExpression(QStringLiteral("^assets/工位1/粗定位_[0-9a-f]{12}\\.ref\\.png$")).match(strA).hasMatch());
    CHECK(strA == strB);                                                                 // 20261007 ZJH 同内容同名
    CHECK(strA != strC);                                                                 // 20261007 ZJH 不同内容不同名（不会互相覆盖）
    // 20261007 ZJH 临时文件不留：资产目录里没有 .tmp- 文件
    CHECK(QDir(foundation::Paths::recipes() + QStringLiteral("/assets/工位1")).entryList({QStringLiteral("*.tmp-*")}, QDir::Files).isEmpty());
    // 20261007 ZJH 宿主点名了模板（主界面「BV 模板」条就这样做）：按宿主给的
    ctl.setCurrentTemplate(QStringLiteral("p0c0"));
    REQUIRE(ctl.trainCurrentNode(&strErr, &strRefPath));
    CHECK(QRegularExpression(QStringLiteral("^assets/工位1/粗定位\\.p0c0_[0-9a-f]{12}\\.ref\\.png$"))
              .match(paramOf(sol, QStringLiteral("粗定位"), QStringLiteral("refImage")).toString()).hasMatch());
    // 20261007 ZJH 不分品种的 BV 节点：老文件名一字不变
    ctl.setCurrentTemplate(QString());
    REQUIRE(sol.setParam(QStringLiteral("工位1"), QStringLiteral("粗定位"), QStringLiteral("products"), QString(), reg(), &strErr));
    REQUIRE(ctl.trainCurrentNode(&strErr, &strRefPath));
    CHECK(paramOf(sol, QStringLiteral("粗定位"), QStringLiteral("refImage")).toString() == QStringLiteral("assets/工位1/粗定位.ref.png"));
}

namespace {

// 20261007 ZJH P2-5a 评审：一个按品种的 BV 粗定位节点（品种 0 一份区域模板，训练框落在 64×48 工作图里），编辑目标记在品种 0 模板 0
void addBvPerProductNode(Solution* pSol) {
    StationDef st;                                                                       // 20261007 ZJH 工位1
    st.strName = QStringLiteral("工位1");
    FlowNode node;                                                                       // 20261007 ZJH BV 粗定位节点
    node.strName = QStringLiteral("粗定位");
    node.strType = QStringLiteral("BvRoughLocate");
    const QJsonObject oTpl{{QStringLiteral("mode"), QStringLiteral("region")},           // 20261007 ZJH 区域方式
                           {QStringLiteral("modelRoi"), QJsonObject{{"r1", 4}, {"c1", 4}, {"r2", 40}, {"c2", 50}}}};   // 20261007 ZJH 训练框
    node.params.set(QStringLiteral("mode"), QStringLiteral("region"));                   // 20261007 ZJH 缓冲 = 品种 0 模板 0
    node.params.set(QStringLiteral("modelRoi"), oTpl.value(QStringLiteral("modelRoi")).toObject().toVariantMap());
    node.params.set(QStringLiteral("products"), QString::fromUtf8(QJsonDocument(QJsonObject{{"0", oTpl}}).toJson(QJsonDocument::Compact)));   // 20261007 ZJH 按品种
    node.params.set(QStringLiteral("editSlot"), QStringLiteral("0/0"));                  // 20261007 ZJH 正在编辑品种 0 模板 0
    st.flow.nodes.push_back(node);
    pSol->stations.push_back(st);
}

// 20261007 ZJH 一个文件内容的 MD5（十六进制；读不出空串）
QString fileMd5(const QString& strPath) {
    QFile f(strPath);                                                                    // 20261007 ZJH 文件
    if (!f.open(QIODevice::ReadOnly)) return QString();                                  // 20261007 ZJH 读不出
    return QString::fromLatin1(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Md5).toHex());   // 20261007 ZJH 摘要
}

}  // namespace

TEST_CASE("NodeSetupController P2-5a 评审 M1：按品种的 BV 粗定位节点训练不递增全局 trainRequest（递增会让节点作废全部品种的缓存）") {
    RootGuard guard;
    Solution sol;                                                                        // 20261007 ZJH 内存方案
    addBvPerProductNode(&sol);
    FakeSetupView view;                                                                  // 20261007 ZJH 假视图
    NodeSetupController ctl(sol, reg(), view);
    view.setController(&ctl);
    ctl.setTarget(QStringLiteral("工位1"), QStringLiteral("粗定位"));
    QString strErr, strRefPath;                                                          // 20261007 ZJH 原因 / 绝对路径
    REQUIRE_MESSAGE(ctl.trainCurrentNode(&strErr, &strRefPath), strErr.toStdString());
    CHECK_FALSE(paramOf(sol, QStringLiteral("粗定位"), QStringLiteral("refImage")).toString().isEmpty());   // 20261007 ZJH 训练图写了
    CHECK(paramOf(sol, QStringLiteral("粗定位"), QStringLiteral("trainRequest")).toLongLong() == 0);       // 20261007 ZJH 计数不动（原来 +1）
}

TEST_CASE("NodeSetupController P2-5a 评审 M2：训练图按内容命名、不原地覆盖——拷品种 0 建品种 1 之后重训品种 0，品种 1 引用的训练图文件内容与摘要不变") {
    RootGuard guard;
    Solution sol;                                                                        // 20261007 ZJH 内存方案
    addBvPerProductNode(&sol);
    BvTemplateEditor ed(sol, reg());                                                     // 20261007 ZJH 按品种编辑模板的逻辑层
    ed.setHooks(quartz::app::makeBvTemplateHooks(nullptr));                              // 20261007 ZJH 组合根钩子
    FakeSetupView view;                                                                  // 20261007 ZJH 假视图
    NodeSetupController ctl(sol, reg(), view);
    view.setController(&ctl);
    ctl.setTarget(QStringLiteral("工位1"), QStringLiteral("粗定位"));
    ctl.setCurrentTemplate(bvSlotFileTag(BvSlotRef{0, 0}));                              // 20261007 ZJH 主界面「BV 模板」条点名品种 0 模板 0
    const QString strSt = QStringLiteral("工位1"), strNd = QStringLiteral("粗定位");     // 20261007 ZJH 工位 / 节点
    QString strErr, strRefPath;                                                          // 20261007 ZJH 原因 / 绝对路径
    REQUIRE_MESSAGE(ctl.trainCurrentNode(&strErr, &strRefPath), strErr.toStdString());   // 20261007 ZJH 训品种 0（内容 A）
    REQUIRE_MESSAGE(ed.mirror(strSt, strNd, nullptr, &strErr), strErr.toStdString());    // 20261007 ZJH 写回品种 0
    const QString strRelA = paramOf(sol, strNd, QStringLiteral("refImage")).toString();  // 20261007 ZJH 品种 0 的训练图
    const QString strFullA = foundation::Paths::recipes() + QLatin1Char('/') + strRelA;  // 20261007 ZJH 绝对路径
    const QString strMd5A = fileMd5(strFullA);                                           // 20261007 ZJH 内容 A 的摘要
    REQUIRE_FALSE(strMd5A.isEmpty());
    REQUIRE_MESSAGE(ed.createSlot(strSt, strNd, BvSlotRef{1, 0}, BvTemplateEditor::NewFrom::CopyCurrent, &strErr), strErr.toStdString());   // 20261007 ZJH 拷品种 0 建品种 1
    CHECK(bvSlotTemplate(ed.productSets(strSt, strNd), BvSlotRef{1, 0}).value(QStringLiteral("refImage")).toString() == strRelA);   // 20261007 ZJH 副本引用同一个文件
    REQUIRE_MESSAGE(ed.selectTarget(strSt, strNd, BvSlotRef{0, 0}, &strErr), strErr.toStdString());   // 20261007 ZJH 回到品种 0
    view.m_dGrayOffset = 77.0;                                                           // 20261007 ZJH 换一张内容不同的工作图
    REQUIRE_MESSAGE(ctl.trainCurrentNode(&strErr, &strRefPath), strErr.toStdString());   // 20261007 ZJH 重训品种 0（内容 B）
    REQUIRE_MESSAGE(ed.mirror(strSt, strNd, nullptr, &strErr), strErr.toStdString());    // 20261007 ZJH 写回品种 0
    const BvProductSets sets = ed.productSets(strSt, strNd);                             // 20261007 ZJH 品种模板
    const QString strRelB = bvSlotTemplate(sets, BvSlotRef{0, 0}).value(QStringLiteral("refImage")).toString();   // 20261007 ZJH 品种 0 的新训练图
    CHECK(strRelB != strRelA);                                                           // 20261007 ZJH 内容变了：文件名跟着变
    CHECK(bvSlotTemplate(sets, BvSlotRef{1, 0}).value(QStringLiteral("refImage")).toString() == strRelA);   // 20261007 ZJH 副本仍引用 A
    CHECK(fileMd5(strFullA) == strMd5A);                                                 // 20261007 ZJH A 的内容没被盖掉（原来同名原地覆盖）
    CHECK(fileMd5(foundation::Paths::recipes() + QLatin1Char('/') + strRelB) != strMd5A);   // 20261007 ZJH B 是新内容
}

TEST_CASE("NodeSetupController P2-5a 复审 Minor 6：内容命名的位置上已有一份内容不同的文件 = 坏文件——训练照样成功，原子替换成正确内容（不再报「已存在但内容不同」拒训）") {
    RootGuard guard;
    Solution sol;                                                                        // 20261007 ZJH 内存方案
    addBvPerProductNode(&sol);                                                           // 20261007 ZJH 按品种的 BV 节点
    FakeSetupView view;                                                                  // 20261007 ZJH 假视图
    NodeSetupController ctl(sol, reg(), view);
    view.setController(&ctl);
    ctl.setTarget(QStringLiteral("工位1"), QStringLiteral("粗定位"));
    view.m_dGrayOffset = 61.0;                                                           // 20261007 ZJH 本用例专用的一张图（与别的用例的文件名不撞）
    QString strErr, strRefPath;                                                          // 20261007 ZJH 原因 / 绝对路径
    REQUIRE_MESSAGE(ctl.trainCurrentNode(&strErr, &strRefPath), strErr.toStdString());   // 20261007 ZJH 第一次：正常落盘
    const QString strGood = fileMd5(strRefPath);                                         // 20261007 ZJH 正确内容的摘要
    REQUIRE_FALSE(strGood.isEmpty());
    {
        QFile f(strRefPath);                                                             // 20261007 ZJH 同名文件被写坏（半截拷贝 / 手工改过）
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));                     // 20261007 ZJH 截断重写
        f.write("corrupted");                                                            // 20261007 ZJH 写进垃圾
    }
    REQUIRE(fileMd5(strRefPath) != strGood);                                             // 20261007 ZJH 确实坏了
    const bool bOk = ctl.trainCurrentNode(&strErr, &strRefPath);                         // 20261007 ZJH 同一张图再训一次
    INFO(strErr.toStdString());
    CHECK(bOk);                                                                          // 20261007 ZJH 原来：拒训「已存在但内容不同」
    CHECK(fileMd5(strRefPath) == strGood);                                               // 20261007 ZJH 坏文件被替换成正确内容
    CHECK(QDir(QFileInfo(strRefPath).absolutePath()).entryList({QStringLiteral("*.tmp-*")}, QDir::Files).isEmpty());   // 20261007 ZJH 不留临时文件
    view.m_dGrayOffset = 0.0;                                                            // 20261007 ZJH 复原
}

TEST_CASE("NodeSetupController P2-5a 复审 Minor 5：按品种节点点「训练」而输入没变（同一张图、同摘要）——不重训也如实说；递增一次 trainRequest，"
          "让节点只把写回目标那一份「上次训练失败」的缓存作废重试（节点那一侧见 TestBvTemplateEdit）") {
    RootGuard guard;
    Solution sol;                                                                        // 20261007 ZJH 内存方案
    addBvPerProductNode(&sol);                                                           // 20261007 ZJH 按品种的 BV 节点
    FakeSetupView view;                                                                  // 20261007 ZJH 假视图
    NodeSetupController ctl(sol, reg(), view);
    view.setController(&ctl);
    ctl.setTarget(QStringLiteral("工位1"), QStringLiteral("粗定位"));
    view.m_dGrayOffset = 62.0;                                                           // 20261007 ZJH 本用例专用的一张图
    QString strErr, strRefPath;                                                          // 20261007 ZJH 原因 / 绝对路径
    REQUIRE_MESSAGE(ctl.trainCurrentNode(&strErr, &strRefPath), strErr.toStdString());   // 20261007 ZJH 第一次：训练图变了
    CHECK(paramOf(sol, QStringLiteral("粗定位"), QStringLiteral("trainRequest")).toLongLong() == 0);   // 20261007 ZJH 评审 M1：变了不递增
    const QString strRel = paramOf(sol, QStringLiteral("粗定位"), QStringLiteral("refImage")).toString();   // 20261007 ZJH 第一次的训练图
    REQUIRE_MESSAGE(ctl.trainCurrentNode(&strErr, &strRefPath), strErr.toStdString());   // 20261007 ZJH 同一张图再训
    CHECK(paramOf(sol, QStringLiteral("粗定位"), QStringLiteral("refImage")).toString() == strRel);   // 20261007 ZJH 训练图没变（内容寻址同名）
    CHECK(paramOf(sol, QStringLiteral("粗定位"), QStringLiteral("trainRequest")).toLongLong() == 1);  // 20261007 ZJH 输入没变：递增一次（节点只重试失败的那一份）
    view.m_dGrayOffset = 0.0;                                                            // 20261007 ZJH 复原
}
