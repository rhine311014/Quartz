// 20260909 ZJH U1-d Task 4：NodeSetupController（训练链 / 掩模-负区域会话 / 检视 / ROI 收放）的纯逻辑用例。
// 视图依赖走 ISetupView 假实现（FakeSetupView，记录调用序列），控制器与假视图都不碰任何 QWidget——本测试
// 进程只有 QCoreApplication（见 TestMain.cpp），构造部件会直接断言退出。
//
// 20260909 ZJH 为什么要把 Paths::setRoot 换到临时目录：训练链写的是 `<root>/recipes/assets/<工位>/<节点>.ref.png`，
// 不换根就会往真实构建目录里写文件、污染下一次冒烟与手工验收。用完必须还原（RootGuard 析构里 setRoot("")），
// 否则 Paths 是**进程级**单例，后面跑到的用例（TestClockPaths / 无头测试）会拿着一个已经被删掉的临时目录当根
#include <doctest/doctest.h>

#include "ISetupView.h"
#include "NodeSetupController.h"
#include "Paths.h"
#include "PluginHost.h"
#include "RegionEditSession.h"
#include "Solution.h"
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QFile>
#include <QStringList>
#include <QTemporaryDir>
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
    bool        m_bFrozen = false;                      // frozen() 的支撑变量，由 setFrozen 改写
    bool        m_bRoiEditing = false;                  // roiEditing() 的支撑变量，由 begin/endRoiEdit 改写
    bool        m_bRoiButtons = false;                  // 确定/取消是否可见
    QString     m_strLastInfo;                          // 最近一次 setRegionInfo 的文本
    int         m_nLastBarMode = -1;                    // 最近一次 setRegionBarMode 的模式

    // 20260909 ZJH 工作图：64×48 的常值灰度图。训练链要把它 WriteImage 成参考图，必须是一张真能落盘的 HALCON 图
    HalconCpp::HImage workingImage() const override {
        HalconCpp::HImage img;
        img.GenImageConst("byte", 64, 48);
        return img;
    }
    void beginStaticImage(const HalconCpp::HImage&) override { m_lstCalls << QStringLiteral("beginStaticImage"); }
    void endStaticImage() override { m_lstCalls << QStringLiteral("endStaticImage"); }
    void setStaticOverlays(const QVector<abi::OverlayItem>& vec) override {
        m_lstCalls << QStringLiteral("setStaticOverlays(%1)").arg(vec.size());
    }
    void setEditRegion(const HalconCpp::HRegion&, const QString&) override { m_lstCalls << QStringLiteral("setEditRegion"); }
    void clearEditRegion() override { m_lstCalls << QStringLiteral("clearEditRegion"); }
    void beginRoiEdit(const QString& strShape, const QVariantMap&) override {
        m_lstCalls << QStringLiteral("beginRoiEdit(%1)").arg(strShape);
        m_bRoiEditing = true;   // 真 HalconView 成功挂上 drawing object 之后 roiEditing() 就为真，这里同款
    }
    void endRoiEdit(bool bAccept) override {
        m_lstCalls << QStringLiteral("endRoiEdit(%1)").arg(bAccept ? 1 : 0);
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
    void setRoiButtonsVisible(bool bVisible) override {
        m_lstCalls << QStringLiteral("setRoiButtonsVisible(%1)").arg(bVisible ? 1 : 0);
        m_bRoiButtons = bVisible;
    }
    void setFrozen(bool bFrozen) override {
        m_lstCalls << QStringLiteral("setFrozen(%1)").arg(bFrozen ? 1 : 0);
        m_bFrozen = bFrozen;
    }
    bool frozen() const override { return m_bFrozen; }
    void setFreezeEnabled(bool bEnabled) override { m_lstCalls << QStringLiteral("setFreezeEnabled(%1)").arg(bEnabled ? 1 : 0); }
};

// 20260909 ZJH 方案取构建目录里那份 default.json（含 工位1/形状匹配 这个 ShapeMatch 节点）——手工拼一份方案
// 也行，但那样断言的就不是"产品真正会加载的那份配方"了；节点名/类型对不上时用例会当场 REQUIRE 失败，
// 比在别处静默走样好查
bool loadDefaultSolution(Solution* pOut) {
    QString strErr;
    return pOut->load(QCoreApplication::applicationDirPath() + QStringLiteral("/recipes/default.json"), &strErr);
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
    QList<bool> lstLock;
    ctl.setHooks([&lstLock](bool bLock) { lstLock << bLock; }, nullptr, nullptr);
    ctl.setTarget(QStringLiteral("工位1"), QStringLiteral("形状匹配"));
    // 会话必须画在参考图上：先训练一次把 refImage 写出来，否则 beginRegionSession 会走弹框拒绝那一支
    QString strErr, strRefPath;
    REQUIRE(ctl.trainCurrentNode(&strErr, &strRefPath));

    view.m_lstCalls.clear();
    REQUIRE(ctl.beginRegionSession(RegionEditSession::Kind::Mask));
    CHECK(ctl.sessionActive());
    CHECK(view.m_lstCalls.contains(QStringLiteral("beginStaticImage")));
    CHECK(view.m_lstCalls.contains(QStringLiteral("setFrozen(1)")));       // enterRoiUi 自动冻结
    CHECK(view.m_lstCalls.contains(QStringLiteral("setFreezeEnabled(0)"))); // 编辑期不许换帧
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
    CHECK(view.m_lstCalls.contains(QStringLiteral("endStaticImage")));
    CHECK(view.m_lstCalls.contains(QStringLiteral("clearEditRegion")));
    CHECK(view.m_nLastBarMode == SetupRegionBar::Hidden);                     // 区域条收回去
    CHECK(view.m_lstCalls.contains(QStringLiteral("setFrozen(0)")));          // 本流程加的冻结还回去
    CHECK(lstLock == QList<bool>({true, false}));                             // 成对：进来 true，收尾 false
}

TEST_CASE("NodeSetupController: ROI 请求→冻结/按钮现身→确定经 fnApplyRoi 提交；会话期不走这条路") {
    RootGuard guard;
    Solution sol;
    REQUIRE(loadDefaultSolution(&sol));

    FakeSetupView view;
    NodeSetupController ctl(sol, reg(), view);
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

    // 用户点「确定」：真 HalconView 是 endRoiEdit(true) → roiEdited，这里按同样的次序驱动
    view.endRoiEdit(true);
    ctl.onRoiEdited(roi);
    REQUIRE(vecApplied.size() == 1);
    CHECK(vecApplied.at(0).strKey == QStringLiteral("modelRoi"));
    CHECK(vecApplied.at(0).strStation == QStringLiteral("工位1"));   // 按**发起时钉住**的工位/节点提交
    CHECK(vecApplied.at(0).strNode == QStringLiteral("形状匹配"));
    CHECK(vecApplied.at(0).roi == roi);
    CHECK_FALSE(view.m_bRoiButtons);      // 收尾：确定/取消收起
    CHECK_FALSE(view.frozen());           // 本流程加的冻结还回去
    CHECK_FALSE(ctl.sessionActive());

    // 会话期的「确定」是「加入一笔」，绝不能走 fnApplyRoi（那会把一笔候选图形当成 ROI 参数提交进配方）
    QString strErr, strRefPath;
    REQUIRE(ctl.trainCurrentNode(&strErr, &strRefPath));
    REQUIRE(ctl.beginRegionSession(RegionEditSession::Kind::Mask));
    ctl.onRegionNewShape();
    const int nBefore = vecApplied.size();
    view.endRoiEdit(true);
    ctl.onRoiEdited(roi);
    CHECK(vecApplied.size() == nBefore);          // 没有新的参数提交
    CHECK(view.m_strLastInfo.contains(QStringLiteral("已加入")));   // 走的是会话分支：累计笔数
    ctl.onRegionCancel();
    CHECK_FALSE(ctl.sessionActive());
}
