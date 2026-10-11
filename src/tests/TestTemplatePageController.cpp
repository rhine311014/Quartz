// 20261011 ZJH Q2c-T8：模板制作页控制器的用例（设计 §5–§7）。真方案 + 真注册表 + 临时 recipes 目录 + 假评估器（作业线程上按
// 「是不是候选（参考图带版本标签）× 是不是样本（灰度 100）」给分，能切成「候选在样本上找不到」）。
// 钉：缺省图像来源、换图评估、草稿与状态字、训练通过（一批写、v1 原有 + v2、审计一条、候选文件留着）、训练不过（参数不动、候选删光、
// 记最近一次回测、审计、草稿留着）、撤回（回到那一版、不新增版本；文件被改拒绝）、查找期参数、权限、忙时拒、多模板增删、BV 分品种与拷贝。
#include <doctest/doctest.h>
#include "AsmTrunk.h"
#include "AssemblyDef.h"
#include "BvTemplateEdit.h"
#include "BvTemplateWiring.h"
#include "Logger.h"
#include "PluginHost.h"
#include "Solution.h"
#include "TemplateEval.h"
#include "TemplateList.h"
#include "I18n.h"   // 20261011 ZJH Q2c 评审 F15：装英文译文，看审计是不是照旧中文
#include "TemplateVersions.h"   // 20261011 ZJH Q2c 评审 F6：读版本里的文件指纹
#include "TemplatePageController.h"
#include "ToolRegistry.h"

#include <HalconCpp.h>
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QSignalSpy>
#include <QFile>
#include <QJsonObject>
#include <QMutex>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>

using namespace quartz;
using namespace quartz::vision;
using namespace quartz::ui;
using namespace quartz::assembly;
using namespace HalconCpp;

namespace {
ToolRegistry& ctlReg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}
QVariantMap ctlRoi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
// 20261011 ZJH 一张灰度为 nGray 的图（训练图 / 当前帧 50，样本 100）
HImage grayImage(int nGray) {
    HImage img;
    img.GenImageConst("byte", 64, 64);
    return img.ScaleImage(0.0, static_cast<double>(nGray));
}
// 20261011 ZJH 假评估器的剧本（作业线程上读，原子量）
struct FakeScript {
    std::atomic_int  nCalls{0};                    // 被叫了几次
    std::atomic_bool bCandFailOnSamples{false};    // 候选在样本上找不到（退步）
    std::atomic_int  nSleepMs{0};                  // 每次评估睡多久（拉长作业，测忙时拒）
    std::atomic_bool bThrow{false};                // 20261011 ZJH Q2c 评审 F5：评估时抛异常（插件训练炸了）
    std::atomic_bool bCandNaNOnSamples{false};     // 20261011 ZJH Q2c 评审 F12：候选在样本上给 NaN 分（BV 找不到时就是 NaN）
    QMutex           mutex;                        // 20261011 ZJH Q2c 评审 F6：护下面这张表（作业线程写、用例读）
    QStringList      lstModelFiles;                // 20261011 ZJH Q2c 评审 F6：评估收到的 modelFile 覆盖
};
// 20261011 ZJH 目标里候选的参考图：单份看 refImage；多模板看启用的那一份
QString candidateRefOf(const EvalTarget& t) {
    if (t.overrides.contains(keyTemplates())) {
        for (const TemplateItem& it : parseTemplates(t.overrides.value(keyTemplates()).toString())) {
            if (it.bOn) return it.strRefImage;
        }
    }
    return t.overrides.value(QStringLiteral("refImage")).toString();
}
class FakeEvaluator : public ITemplateEvaluator {
public:
    explicit FakeEvaluator(std::shared_ptr<FakeScript> p) : m_p(std::move(p)) {}
    EvalOutcome evaluate(const EvalTarget& t, const HImage& img) override {
        ++m_p->nCalls;
        if (m_p->nSleepMs.load() > 0) QThread::msleep(static_cast<unsigned long>(m_p->nSleepMs.load()));
        if (m_p->bThrow.load()) throw std::runtime_error("plugin training blew up");   // 20261011 ZJH Q2c 评审 F5
        if (t.overrides.contains(QStringLiteral("modelFile"))) {   // 20261011 ZJH Q2c 评审 F6：记下这一回让节点把模型写到哪
            QMutexLocker l(&m_p->mutex);
            m_p->lstModelFiles << t.overrides.value(QStringLiteral("modelFile")).toString();
        }
        EvalOutcome o;
        o.bRan = true;
        const bool bCand = candidateRefOf(t).contains(QStringLiteral(".v"));   // 20261011 ZJH 候选的参考图带版本标签
        double dMean = 0.0;
        HTuple htDev;
        dMean = img.Intensity(img, &htDev).D();   // 20261011 ZJH 整幅平均灰度：样本 100、训练图 / 当前帧 50
        const bool bSample = dMean > 90.0;
        o.dScore = (bCand && bSample && m_p->bCandFailOnSamples.load()) ? 0.3 : 0.92;
        if (bCand && bSample && m_p->bCandNaNOnSamples.load()) o.dScore = std::numeric_limits<double>::quiet_NaN();   // 20261011 ZJH Q2c 评审 F12
        o.bFound = o.dScore >= t.dThreshold;
        return o;
    }

private:
    std::shared_ptr<FakeScript> m_p;
};
// 20261011 ZJH 审计收集（同 TestTemplateAccess）
struct CtlAuditCapture {
    struct MemorySink : foundation::ILogSink {
        void write(const foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
        mutable QMutex mutex;
        QStringList lines;
    };
    explicit CtlAuditCapture(const QString& strDir) : strLogDir(strDir) {
        QDir().mkpath(strLogDir);
        foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        foundation::Logger::instance().addSink(pMem);
        foundation::LoggerConfig c;
        c.strDir = strLogDir;
        REQUIRE(foundation::Logger::instance().start(c));
    }
    ~CtlAuditCapture() { foundation::Logger::instance().resetForTests(); }
    QStringList auditLines(const QString& strKey) {
        REQUIRE(foundation::Logger::instance().flush());
        QStringList lst;
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit")) && s.contains(strKey)) lst << s;
        }
        return lst;
    }
    QString strLogDir;
    std::shared_ptr<MemorySink> pMem;
};
// 20261011 ZJH 等一个信号（最多 nMs）
template <typename Signal>
bool waitSignal(TemplatePageController* p, Signal sig, int nMs = 30000) {
    QEventLoop loop;
    bool bGot = false;
    QObject::connect(p, sig, &loop, [&]() {
        bGot = true;
        loop.quit();
    });
    QTimer::singleShot(nMs, &loop, &QEventLoop::quit);
    loop.exec();
    return bGot;
}
// 20261011 ZJH Q2c 评审：推事件循环直到作业与控制器都空闲（最多 nMs）
bool waitIdle(TemplatePageController* p, int nMs = 30000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (!p->busy() && (!p->job() || !p->job()->busy())) return true;
    }
    return false;
}
// 20261011 ZJH 检测工位一套：图像源 → 形状匹配（参考图 assets/工位1/形状匹配.ref.png，灰度 50）；两张样本（灰度 100）
struct CtlRig {
    QTemporaryDir tmp;
    QString strRecipes;
    Solution sol;
    std::shared_ptr<FakeScript> pScript = std::make_shared<FakeScript>();
    bool bPermit = true;
    QString strUser = QStringLiteral("工程师甲");   // 20261011 ZJH Q2c 评审 F14：此刻的登录人（用例中途可换）
    std::function<void()> fnInPermit;                // 20261011 ZJH Q2c 评审 F11：权限框开着时发生的事（嵌套事件循环里回测回来重列清单）
    QStringList lstSamples;
    int nReplay = 0;            // 20261011 ZJH Q2c 评审 F13：样本里回放 / 仿真图张数
    QString strSampleProblem;   // 20261011 ZJH Q2c 评审 F13：记录库取不到样本的原因
    std::unique_ptr<CtlAuditCapture> pAudit;
    std::unique_ptr<TemplatePageController> pCtl;
    const QString strKey = QStringLiteral("工位1/形状匹配");
    CtlRig() {
        REQUIRE(tmp.isValid());
        strRecipes = tmp.path() + QStringLiteral("/recipes");
        pAudit = std::make_unique<CtlAuditCapture>(tmp.path() + QStringLiteral("/logs"));
        sol = Solution::makeEmpty(QStringLiteral("控制器"));
        StationDef st;
        st.strName = QStringLiteral("工位1");
        FlowNode src;
        src.strName = QStringLiteral("图像源");
        src.strType = QStringLiteral("ImageSource");
        FlowNode sm;
        sm.strName = QStringLiteral("形状匹配");
        sm.strType = QStringLiteral("ShapeMatch");
        sm.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/形状匹配.ref.png"));
        sm.params.set(QStringLiteral("modelRoi"), ctlRoi(10, 10, 40, 40));
        st.flow.nodes << src << sm;
        st.flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("形状匹配")};
        sol.stations.push_back(st);
        QDir().mkpath(strRecipes + QStringLiteral("/assets/工位1"));
        grayImage(50).WriteImage("png", 0, (strRecipes + QStringLiteral("/assets/工位1/形状匹配.ref.png")).toStdString().c_str());
        QDir().mkpath(tmp.path() + QStringLiteral("/data"));
        for (int i = 0; i < 2; ++i) {
            const QString s = tmp.path() + QStringLiteral("/data/NG_%1.png").arg(i);
            grayImage(100).WriteImage("png", 0, s.toStdString().c_str());
            lstSamples << s;
        }
        TemplatePageHooks h;
        h.fnRecentImages = [this](const QString&, int, bool bNgOnly) {
            RecentSamples r;   // 20261011 ZJH Q2c 评审 F13：带上来历
            if (strSampleProblem.isEmpty()) r.lstPaths = bNgOnly ? QStringList{lstSamples.first()} : lstSamples;
            r.nReplay = nReplay;
            r.strProblem = strSampleProblem;
            return r;
        };
        h.fnCurrentFrame = [](const QString&) {
            auto p = std::make_shared<abi::Frame>();
            p->hoImage = grayImage(50);
            return p;
        };
        h.fnPermitEdit = [this]() {
            if (fnInPermit) fnInPermit();   // 20261011 ZJH Q2c 评审 F11
            return bPermit;
        };
        h.fnUser = [this]() { return strUser; };
        const std::shared_ptr<FakeScript> pS = pScript;
        h.fnMakeEvaluator = [pS]() { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<FakeEvaluator>(pS)); };
        h.strRecipesDir = strRecipes;
        pCtl = std::make_unique<TemplatePageController>(sol, ctlReg(), h);
        pCtl->refresh();
    }
    QString refImage() const { return sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("refImage")).toString(); }
    // 20261011 ZJH 资产目录里带版本标签的文件
    QStringList taggedFiles() const {
        QStringList lst;
        QDirIterator it(strRecipes + QStringLiteral("/assets/工位1"), QDir::Files);
        while (it.hasNext()) {
            const QString f = QFileInfo(it.next()).fileName();
            if (f.contains(QStringLiteral(".v1-")) || f.contains(QStringLiteral(".v2-")) || f.contains(QStringLiteral(".v3-"))) lst << f;
        }
        return lst;
    }
};
}   // namespace

TEST_CASE("Q2c-T8 控制器：缺省训练图、换图评估回来、状态字「未登记」；当前帧与最近一张 NG 图") {
    CtlRig rig;
    REQUIRE(rig.pCtl->entries().vecEntries.size() == 1);
    REQUIRE(rig.pCtl->select(rig.strKey));
    CHECK(rig.pCtl->imageSource() == TplImageSource::Train);   // 20261011 ZJH 有训练图就看训练图
    CHECK(rig.pCtl->image().IsInitialized());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    CHECK(rig.pCtl->lastEval().bRan);
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("未登记"));   // 20261011 ZJH 训过、没有版本记录
    CHECK(rig.pCtl->onlineVersion() == 0);
    rig.pCtl->setImageSource(TplImageSource::Current);
    CHECK(rig.pCtl->imageLabel().contains(QStringLiteral("当前帧")));
    rig.pCtl->setImageSource(TplImageSource::LatestNg);
    CHECK(rig.pCtl->imageLabel().contains(QStringLiteral("NG_0")));
}

TEST_CASE("Q2c-T8 控制器：改框进草稿「已改未训练」；放弃回到线上") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    CHECK(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("已改未训练"));
    CHECK(rig.pCtl->displayRoi().value(QStringLiteral("c2")).toDouble() == 44.0);
    rig.pCtl->discardDraft();
    CHECK_FALSE(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->displayRoi().value(QStringLiteral("c2")).toDouble() == 40.0);
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("未登记"));
}

TEST_CASE("Q2c-T8 控制器：训练通过——一批写参数、v1 原有 + v2、审计一条、候选文件留着、草稿清掉") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    CHECK(rig.refImage().contains(QStringLiteral(".v2-")));   // 20261011 ZJH 第一次经本页生效：原有那份是 v1，新的是 v2
    CHECK(QFile::exists(rig.strRecipes + QLatin1Char('/') + rig.refImage()));
    const QVector<TplVersionRow> rows = rig.pCtl->versionRows();
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].nVersion == 2);   // 20261011 ZJH 新到旧
    CHECK(rows[0].bOnline);
    CHECK(rows[1].nVersion == 1);
    CHECK(rows[1].strNote.contains(QStringLiteral("原有")));
    CHECK(rig.pCtl->onlineVersion() == 2);
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("v2"));
    CHECK_FALSE(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->lastBacktest().value(QStringLiteral("pass")).toBool());
    CHECK(rig.pAudit->auditLines(QStringLiteral("生效 v2")).size() == 1);
}

TEST_CASE("Q2c-T8 控制器：训练不过——参数不动、候选删光、记最近一次回测、审计、草稿留着") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    rig.pScript->bCandFailOnSamples = true;   // 20261011 ZJH 线上版本在样本上找得到、候选找不到 = 退步
    const QString strBefore = rig.refImage();
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    CHECK(rig.refImage() == strBefore);
    CHECK(rig.taggedFiles().isEmpty());   // 20261011 ZJH 候选文件删光
    const QJsonObject last = rig.pCtl->lastBacktest();
    CHECK_FALSE(last.value(QStringLiteral("pass")).toBool());
    CHECK(last.value(QStringLiteral("reason")).toString().contains(QStringLiteral("旧版本找得到")));
    CHECK(rig.pCtl->versionRows().isEmpty());   // 20261011 ZJH 没生效：不登记任何版本
    CHECK(rig.pCtl->draft().dirty());
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("回测未过"));   // 20261011 ZJH Q2c 评审 F23：规格 §7 的状态字（原来写「已改未训练」）
    CHECK(rig.pAudit->auditLines(QStringLiteral("重训未生效")).size() == 1);
}

TEST_CASE("Q2c-T8 控制器：撤回回到那一版、不新增版本；文件被改拒绝撤回") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    const QString strOrig = rig.refImage();
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    REQUIRE(rig.pCtl->onlineVersion() == 2);
    REQUIRE(rig.pCtl->revertTo(1));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::revertFinished));
    CHECK(rig.refImage() == strOrig);
    CHECK(rig.pCtl->onlineVersion() == 1);
    CHECK(rig.pCtl->versionRows().size() == 2);   // 20261011 ZJH 撤回不新增版本
    CHECK(rig.pAudit->auditLines(QStringLiteral("撤回到 v1")).size() == 1);
    // 20261011 ZJH v2 的参考图被人改过：拒绝撤回到 v2，方案不动
    QString strV2Ref;   // 20261011 ZJH v2 的参考图（带 .v2- 标签的那张）
    {
        QDirIterator it(rig.strRecipes + QStringLiteral("/assets/工位1"), QDir::Files);
        while (it.hasNext()) {
            const QString f = it.next();
            if (f.contains(QStringLiteral(".v2-")) && f.endsWith(QStringLiteral(".ref.png"))) strV2Ref = f;
        }
    }
    REQUIRE_FALSE(strV2Ref.isEmpty());
    {
        QFile f(strV2Ref);
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("被改过");
    }
    CHECK_FALSE(rig.pCtl->revertTo(2));
    CHECK(rig.refImage() == strOrig);
}

TEST_CASE("Q2c-T8 控制器：查找期参数改了就生效、不出版本；没权限什么都不动；忙时拒第二次训练") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    REQUIRE(rig.pCtl->setLive(QStringLiteral("minScore"), 0.66));
    CHECK(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("minScore")).toDouble()
          == doctest::Approx(0.66));
    CHECK(rig.pCtl->versionRows().isEmpty());
    rig.bPermit = false;   // 20261011 ZJH 没权限
    CHECK_FALSE(rig.pCtl->setLive(QStringLiteral("minScore"), 0.5));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    CHECK_FALSE(rig.pCtl->train());
    CHECK(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("minScore")).toDouble()
          == doctest::Approx(0.66));
    rig.bPermit = true;
    rig.pScript->nSleepMs = 30;   // 20261011 ZJH 拉长作业
    REQUIRE(rig.pCtl->train());
    CHECK(rig.pCtl->busy());
    CHECK_FALSE(rig.pCtl->train());   // 20261011 ZJH 忙：拒
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
}

TEST_CASE("Q2c-T8 控制器：多模板新增停用的空模板并选中，训练通过启用；删掉回到一份") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    REQUIRE(rig.pCtl->addTemplate());
    const TemplateEntry* pCur = rig.pCtl->current();
    REQUIRE(pCur);
    CHECK(pCur->nTemplate == 1);
    CHECK(rig.pCtl->pillOf(pCur->key()) == QStringLiteral("未训练"));
    const QString strNewKey = pCur->key();
    rig.pCtl->onRoiDrawn(ctlRoi(5, 5, 30, 30));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    const QVector<TemplateItem> vec =
        parseTemplates(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(keyTemplates()).toString());
    REQUIRE(vec.size() == 2);
    CHECK(vec[1].bOn);   // 20261011 ZJH 训练通过：启用
    CHECK(vec[1].strRefImage.contains(QStringLiteral(".v1-")));   // 20261011 ZJH 新模板没有原有那份：第一版就是 v1
    REQUIRE(rig.pCtl->select(strNewKey));
    REQUIRE(rig.pCtl->removeTemplate());
    CHECK(parseTemplates(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(keyTemplates()).toString()).size()
          == 1);
    CHECK_FALSE(rig.pCtl->removeTemplate());   // 20261011 ZJH 只剩一份：拒绝
}

TEST_CASE("Q2c-T8 控制器：装配 Mark 按品种分开（每个品种一份），拷给其他品种（每个品种记一版）") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    Solution sol = Solution::makeEmpty(QStringLiteral("对位控制器"));
    sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
    StationDef st;
    st.strName = QStringLiteral("装配1");
    AssemblyDef d;
    d.lstProducts = QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")};
    d.nProduct = 1;
    storeAssemblyDef(&st, d);
    sol.stations.push_back(st);
    for (bool bTarget : {true, false}) {   // 20261011 ZJH 每个点要一个目标、一个对象位置
        AsmPosition pos;
        pos.strName = bTarget ? QStringLiteral("左目标") : QStringLiteral("左对象");
        pos.strCamera = QStringLiteral("相机1");
        pos.eRole = bTarget ? AsmRole::Target : AsmRole::Object;
        pos.nPoint = 1;
        d.vecPositions.push_back(pos);
    }
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
    BvTemplateEditor ed(sol, ctlReg());
    ed.setHooks(app::makeBvTemplateHooks(nullptr));
    TemplatePageHooks h;
    h.fnPermitEdit = []() { return true; };
    h.fnUser = []() { return QStringLiteral("工程师甲"); };
    const std::shared_ptr<FakeScript> pS = std::make_shared<FakeScript>();
    h.fnMakeEvaluator = [pS]() { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<FakeEvaluator>(pS)); };
    h.strRecipesDir = tmp.path();
    h.pBv = &ed;
    TemplatePageController ctl(sol, ctlReg(), h);
    ctl.refresh();
    REQUIRE(ctl.entries().vecEntries.size() == 2);   // 20261011 ZJH 左目标、左对象两个 Mark（都不分品种）
    const TemplateEntry eFlat = ctl.entries().vecEntries[0];
    REQUIRE(ctl.select(eFlat.key()));
    // 20261011 ZJH 按品种分开：A / B / C 各一份（当前那套）
    REQUIRE(ctl.splitByProduct());
    const BvProductSets sets = ed.productSets(eFlat.strStation, QStringLiteral("Mark"));
    CHECK(sets.size() == 3);
    CHECK(ctl.entries().bHasProductDim);
    CHECK(ctl.entries().nProduct == 1);   // 20261011 ZJH 跟产线当前品种 B
    // 20261011 ZJH 选中的是品种 B 的模板 0；拷给其他品种
    REQUIRE(ctl.current());
    CHECK(ctl.current()->nProduct == 1);
    REQUIRE(ctl.copyToProducts());
    // 20261011 ZJH 品种 A 的模板 0 有了一版「从品种 B 拷贝」
    ctl.setProduct(0);
    REQUIRE(ctl.entries().vecEntries.size() == 2);
    REQUIRE(ctl.select(ctl.entries().vecEntries[0].key()));
    CHECK(ctl.current()->nProduct == 0);
    const QVector<TplVersionRow> rows = ctl.versionRows();
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].strNote.contains(QStringLiteral("拷贝")));
}

TEST_CASE("Q2c-T10 控制器：负区域进草稿「已改未训练」；训练通过写带标签的负区域；清空再训置空") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::imageReady));
    auto fnClutter = [&rig]() { return rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("clutterFile")).toString(); };
    CHECK_FALSE(rig.pCtl->currentClutterRegion(nullptr));   // 20261011 ZJH 线上没有负区域
    HRegion hoClutter;
    hoClutter.GenRectangle1(5.0, 5.0, 9.0, 9.0);
    rig.pCtl->onClutterFinished(hoClutter);
    CHECK(rig.pCtl->draft().bClutter);
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("已改未训练"));
    HRegion hoNow;
    CHECK(rig.pCtl->currentClutterRegion(&hoNow));   // 20261011 ZJH 草稿里那份
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    const QString strC = fnClutter();
    CHECK(strC.contains(QStringLiteral(".v2-")));
    CHECK(strC.endsWith(QStringLiteral(".clutter.hobj")));
    CHECK(QFile::exists(rig.strRecipes + QLatin1Char('/') + strC));
    CHECK(rig.pCtl->currentClutterRegion(nullptr));   // 20261011 ZJH 线上那份读得回来
    // 20261011 ZJH 空区域 = 清空；再训练 → 置空
    rig.pCtl->onClutterFinished(HRegion());
    CHECK(rig.pCtl->draft().bClutterCleared);
    CHECK_FALSE(rig.pCtl->currentClutterRegion(nullptr));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::trainFinished));
    CHECK(fnClutter().isEmpty());
    CHECK(rig.pCtl->onlineVersion() == 3);
}

TEST_CASE("Q2c-T10 控制器：开了取图变换的 BV Mark 只读——训练、撤回都拒，说明去工作台「BV 模板」条") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    Solution sol = Solution::makeEmpty(QStringLiteral("对位变换"));
    sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
    StationDef st;
    st.strName = QStringLiteral("装配1");
    AssemblyDef d;
    storeAssemblyDef(&st, d);
    sol.stations.push_back(st);
    for (bool bTarget : {true, false}) {   // 20261011 ZJH 一个点：目标、对象各一个位置
        AsmPosition pos;
        pos.strName = bTarget ? QStringLiteral("左目标") : QStringLiteral("左对象");
        pos.strCamera = QStringLiteral("相机1");
        pos.eRole = bTarget ? AsmRole::Target : AsmRole::Object;
        pos.nPoint = 1;
        d.vecPositions.push_back(pos);
    }
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
    BvTemplateEditor ed(sol, ctlReg());
    ed.setHooks(app::makeBvTemplateHooks(nullptr));
    TemplatePageHooks h;
    h.fnPermitEdit = []() { return true; };
    const std::shared_ptr<FakeScript> pS = std::make_shared<FakeScript>();
    h.fnMakeEvaluator = [pS]() { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<FakeEvaluator>(pS)); };
    h.strRecipesDir = tmp.path();
    h.pBv = &ed;
    h.fnBvTransferActive = [](const QString&, const QString&) { return true; };   // 20261011 ZJH 装作节点开了旋转
    TemplatePageController ctl(sol, ctlReg(), h);
    QStringList lstMsg;   // 20261011 ZJH 控制器说的话
    QObject::connect(&ctl, &TemplatePageController::message, [&lstMsg](const QString& s, int) { lstMsg << s; });
    ctl.refresh();
    REQUIRE_FALSE(ctl.entries().vecEntries.isEmpty());
    REQUIRE(ctl.select(ctl.entries().vecEntries[0].key()));
    CHECK(ctl.transferLocked());
    CHECK(ctl.statusText().contains(QStringLiteral("取图变换")));
    ctl.onRoiDrawn(ctlRoi(10, 10, 40, 40));
    CHECK_FALSE(ctl.train());
    CHECK_FALSE(ctl.busy());
    REQUIRE_FALSE(lstMsg.isEmpty());
    CHECK(lstMsg.last().contains(QStringLiteral("BV 模板")));
    lstMsg.clear();
    CHECK_FALSE(ctl.revertTo(1));
    REQUIRE_FALSE(lstMsg.isEmpty());
    CHECK(lstMsg.last().contains(QStringLiteral("BV 模板")));   // 20261011 ZJH 拒绝的原因是变换锁（不是「没有这一版」）
    // 20261011 ZJH 没开变换：不锁
    h.fnBvTransferActive = [](const QString&, const QString&) { return false; };
    TemplatePageController ctl2(sol, ctlReg(), h);
    ctl2.refresh();
    REQUIRE(ctl2.select(ctl2.entries().vecEntries[0].key()));
    CHECK_FALSE(ctl2.transferLocked());
}

TEST_CASE("Q2c 评审 F1 回测算完、结果还没派发时换型：结果作废——参数不动、不登记版本、不记最近一次回测、候选删光") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    const QString strBefore = rig.refImage();
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    QSignalSpy spyDone(rig.pCtl.get(), &TemplatePageController::trainFinished);
    REQUIRE(rig.pCtl->train());
    QThread::msleep(800);   // 20261011 ZJH 不推事件循环：作业线程跑完、结果排在界面线程的队列里
    rig.pCtl->reset();      // 20261011 ZJH 换型（组合根在 recipeChanged 里调）——此刻结果还没派发
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spyDone.count() == 1);
    CHECK_FALSE(spyDone.at(0).at(0).toBool());
    CHECK(rig.refImage() == strBefore);       // 20261011 ZJH 没写进「新配方」
    CHECK(rig.taggedFiles().isEmpty());       // 20261011 ZJH 候选删光
    REQUIRE(rig.pCtl->select(rig.strKey));
    CHECK(rig.pCtl->versionRows().isEmpty());     // 20261011 ZJH 没登记原有那份、没有新版本
    CHECK(rig.pCtl->lastBacktest().isEmpty());    // 20261011 ZJH 不往新配方的版本库记最近一次回测
    CHECK(rig.pAudit->auditLines(QStringLiteral("生效")).isEmpty());
}

TEST_CASE("Q2c 评审 F1 撤回的评估算完、还没派发时换型：撤回作废，参数不动") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->onlineVersion() == 2);
    const QString strV2 = rig.refImage();
    QSignalSpy spyRev(rig.pCtl.get(), &TemplatePageController::revertFinished);
    REQUIRE(rig.pCtl->revertTo(1));
    QThread::msleep(500);   // 20261011 ZJH 撤回那次评估算完、结果排着
    rig.pCtl->reset();
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spyRev.count() == 1);
    CHECK_FALSE(spyRev.at(0).at(0).toBool());
    CHECK(rig.refImage() == strV2);   // 20261011 ZJH 没撤回去
}

TEST_CASE("Q2c 评审 F3 训练排在评估后面时点停止：当场作废，不跑回测、不生效、候选删光") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    const QString strBefore = rig.refImage();
    rig.pScript->nSleepMs = 400;   // 20261011 ZJH 评估慢：训练会排在它后面
    rig.pCtl->setImageSource(TplImageSource::Current);   // 20261011 ZJH 换图 → 作业开始评估
    REQUIRE(rig.pCtl->job()->busy());
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    QSignalSpy spyDone(rig.pCtl.get(), &TemplatePageController::trainFinished);
    REQUIRE(rig.pCtl->train());   // 20261011 ZJH 排着
    CHECK(rig.pCtl->busy());
    rig.pCtl->stop();
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spyDone.count() == 1);
    CHECK_FALSE(spyDone.at(0).at(0).toBool());
    CHECK(rig.refImage() == strBefore);
    CHECK(rig.taggedFiles().isEmpty());
}

TEST_CASE("Q2c 评审 F3 撤回进行中点停止：回来的结果作废，参数不动") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->onlineVersion() == 2);
    const QString strV2 = rig.refImage();
    rig.pScript->nSleepMs = 400;
    QSignalSpy spyRev(rig.pCtl.get(), &TemplatePageController::revertFinished);
    REQUIRE(rig.pCtl->revertTo(1));
    rig.pCtl->stop();
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spyRev.count() == 1);
    CHECK_FALSE(spyRev.at(0).at(0).toBool());
    CHECK(rig.refImage() == strV2);
}

TEST_CASE("Q2c 评审 F5 评估器抛异常：进程不崩，训练按没生效收尾、说原因，作业空出来") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pScript->bThrow = true;
    QStringList lstMsg;
    QObject::connect(rig.pCtl.get(), &TemplatePageController::message, [&lstMsg](const QString& s, int) { lstMsg << s; });
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    QSignalSpy spyDone(rig.pCtl.get(), &TemplatePageController::trainFinished);
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(spyDone.count() == 1);
    CHECK_FALSE(spyDone.at(0).at(0).toBool());
    CHECK(rig.taggedFiles().isEmpty());
    REQUIRE_FALSE(lstMsg.isEmpty());
    CHECK(lstMsg.last().contains(QStringLiteral("plugin training blew up")));
    rig.pScript->bThrow = false;   // 20261011 ZJH 作业还能接着用
    CHECK(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
}

TEST_CASE("Q2c 评审 F12 分数是 NaN（BV 找不到）：按 0 分算，失败原因里不出现 nan") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pScript->bCandNaNOnSamples = true;
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    const QString strReason = rig.pCtl->lastBacktest().value(QStringLiteral("reason")).toString();
    INFO(strReason.toStdString());
    CHECK_FALSE(rig.pCtl->lastBacktest().value(QStringLiteral("pass")).toBool());
    CHECK_FALSE(strReason.contains(QStringLiteral("nan"), Qt::CaseInsensitive));
}

TEST_CASE("Q2c 评审 F10 有版本后又被属性面板改成「未登记」，这时重训：先把当时那份登记成一版，撤回得了") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->onlineVersion() == 2);
    // 20261011 ZJH 有人在属性面板里直接改了模型框（专家后门）→ 线上「未登记」
    QString strErr;
    REQUIRE(rig.sol.setParam(QStringLiteral("工位1"), QStringLiteral("形状匹配"), QStringLiteral("modelRoi"), ctlRoi(8, 8, 50, 50), ctlReg(), &strErr));
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->onlineVersion() == 0);
    rig.pCtl->onRoiDrawn(ctlRoi(14, 14, 46, 46));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pCtl->versionRows().size() == 4);   // 20261011 ZJH v1 原有、v2、v3（属性面板改的那份）、v4
    REQUIRE(rig.pCtl->revertTo(3));
    REQUIRE(waitIdle(rig.pCtl.get()));
    const QVariantMap roi = rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("modelRoi")).toMap();
    CHECK(roi.value(QStringLiteral("c2")).toDouble() == doctest::Approx(50.0));   // 20261011 ZJH 回到属性面板改的那份
}

TEST_CASE("Q2c 评审 F11 权限框开着时清单被重列（嵌套事件循环里回测回来）：改查找期参数照样写对那一条，不碰悬空指针") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.fnInPermit = [&rig]() { rig.pCtl->refresh(); };   // 20261011 ZJH 清单重建：旧条目的内存放掉
    CHECK(rig.pCtl->setLive(QStringLiteral("minScore"), 0.61));
    CHECK(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(QStringLiteral("minScore")).toDouble()
          == doctest::Approx(0.61));
}

TEST_CASE("Q2c 评审 F14 版本与审计记的是点「训练」的人，不是回测结束时的登录人") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pScript->nSleepMs = 150;
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    rig.strUser = QStringLiteral("工程师乙");   // 20261011 ZJH 回测期间换了人
    REQUIRE(waitIdle(rig.pCtl.get()));
    const QVector<TplVersionRow> rows = rig.pCtl->versionRows();
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strUser == QStringLiteral("工程师甲"));
    CHECK(rows[1].strUser == QStringLiteral("工程师甲"));
}

namespace {
// 20261011 ZJH Q2c 评审：装配 Mark 一套（同「按品种分开 / 拷给其他品种」那条用例）；顶层参考图写好（模板是训练过的）
struct BvCtlRig {
    QTemporaryDir tmp;
    Solution sol = Solution::makeEmpty(QStringLiteral("对位修正"));
    std::unique_ptr<BvTemplateEditor> pEd;
    std::unique_ptr<TemplatePageController> pCtl;
    TemplateEntry eFlat;   // 左目标那个 Mark（不分品种）
    explicit BvCtlRig(bool bHooks = true) {
        REQUIRE(tmp.isValid());
        sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
        StationDef st;
        st.strName = QStringLiteral("装配1");
        AssemblyDef d;
        d.lstProducts = QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")};
        d.nProduct = 1;
        storeAssemblyDef(&st, d);
        sol.stations.push_back(st);
        for (bool bTarget : {true, false}) {
            AsmPosition pos;
            pos.strName = bTarget ? QStringLiteral("左目标") : QStringLiteral("左对象");
            pos.strCamera = QStringLiteral("相机1");
            pos.eRole = bTarget ? AsmRole::Target : AsmRole::Object;
            pos.nPoint = 1;
            d.vecPositions.push_back(pos);
        }
        AsmTableChange chg;
        QString strErr;
        REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
        pEd = std::make_unique<BvTemplateEditor>(sol, ctlReg());
        if (bHooks) pEd->setHooks(app::makeBvTemplateHooks(nullptr));
        TemplatePageHooks h;
        h.fnPermitEdit = []() { return true; };
        const std::shared_ptr<FakeScript> pS = std::make_shared<FakeScript>();
        h.fnMakeEvaluator = [pS]() { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<FakeEvaluator>(pS)); };
        h.strRecipesDir = tmp.path();
        h.pBv = pEd.get();
        pCtl = std::make_unique<TemplatePageController>(sol, ctlReg(), h);
        pCtl->refresh();
        REQUIRE_FALSE(pCtl->entries().vecEntries.isEmpty());
        eFlat = pCtl->entries().vecEntries[0];
        // 20261011 ZJH 顶层参考图（文件真写出来）：模板是训练过的
        QDir().mkpath(tmp.path() + QStringLiteral("/assets"));
        grayImage(50).WriteImage("png", 0, (tmp.path() + QStringLiteral("/assets/mark.png")).toStdString().c_str());
        REQUIRE_MESSAGE(sol.setParam(eFlat.strStation, eFlat.strNode, QStringLiteral("refImage"), QStringLiteral("assets/mark.png"), ctlReg(), &strErr), strErr.toStdString());
        pCtl->refresh();
    }
};
}   // namespace

TEST_CASE("Q2c 评审 F4 多模板撤回到没原点的一版：那一份的原点撤掉，线上认得出是那一版") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->addTemplate());   // 20261011 ZJH 收成多模板：第一份 = 原来那份（训练过、没原点）
    QString strFirst;   // 20261011 ZJH 第一份的条目键
    for (const TemplateEntry& x : rig.pCtl->entries().vecEntries) {
        if (x.nTemplate == 0) strFirst = x.key();
    }
    REQUIRE_FALSE(strFirst.isEmpty());
    REQUIRE(rig.pCtl->select(strFirst));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onOriginClicked(20.0, 22.0);   // 20261011 ZJH 草稿里设原点
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->onlineVersion() == 2);   // 20261011 ZJH v1 原有（没原点）、v2（有原点）
    auto fnItem0 = [&rig]() {
        const QVector<TemplateItem> vec =
            parseTemplates(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(keyTemplates()).toString());
        return vec.isEmpty() ? TemplateItem() : vec[0];
    };
    REQUIRE(fnItem0().bHasOrigin);
    REQUIRE(rig.pCtl->revertTo(1));
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK_FALSE(fnItem0().bHasOrigin);           // 20261011 ZJH 原点撤掉了
    CHECK(rig.pCtl->onlineVersion() == 1);        // 20261011 ZJH 线上认得出是 v1（不是「未登记」）
}

TEST_CASE("Q2c 评审 F6 灰度匹配离线评估：模型文件一律写到临时目录，不碰产线那份；版本指纹只记源文件") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strRecipes = tmp.path() + QStringLiteral("/recipes");
    CtlAuditCapture audit(tmp.path() + QStringLiteral("/logs"));
    Solution sol = Solution::makeEmpty(QStringLiteral("灰度"));
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    FlowNode ncc;
    ncc.strName = QStringLiteral("灰度");
    ncc.strType = QStringLiteral("NccMatch");
    ncc.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/灰度.ref.png"));
    ncc.params.set(QStringLiteral("modelRoi"), ctlRoi(10, 10, 40, 40));
    ncc.params.set(QStringLiteral("modelFile"), QStringLiteral("assets/工位1/灰度.ncm"));
    st.flow.nodes << src << ncc;
    st.flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("灰度")};
    sol.stations.push_back(st);
    QDir().mkpath(strRecipes + QStringLiteral("/assets/工位1"));
    grayImage(50).WriteImage("png", 0, (strRecipes + QStringLiteral("/assets/工位1/灰度.ref.png")).toStdString().c_str());
    {
        QFile f(strRecipes + QStringLiteral("/assets/工位1/灰度.ncm"));   // 20261011 ZJH 产线那份模型（字节随便，不许被改）
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("production-model");
    }
    const std::shared_ptr<FakeScript> pS = std::make_shared<FakeScript>();
    TemplatePageHooks h;
    h.fnPermitEdit = []() { return true; };
    h.fnMakeEvaluator = [pS]() { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<FakeEvaluator>(pS)); };
    h.strRecipesDir = strRecipes;
    TemplatePageController ctl(sol, ctlReg(), h);
    ctl.refresh();
    REQUIRE(ctl.entries().vecEntries.size() == 1);
    REQUIRE(ctl.select(ctl.entries().vecEntries[0].key()));
    REQUIRE(waitIdle(&ctl));
    ctl.onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(ctl.train());
    REQUIRE(waitIdle(&ctl));
    REQUIRE(ctl.onlineVersion() == 2);
    QStringList lstSeen;
    {
        QMutexLocker l(&pS->mutex);
        lstSeen = pS->lstModelFiles;
    }
    INFO(lstSeen.join(QStringLiteral(" | ")).toStdString());
    REQUIRE_FALSE(lstSeen.isEmpty());
    for (const QString& f : lstSeen) {
        CHECK_FALSE(f.startsWith(QStringLiteral("assets/")));   // 20261011 ZJH 不是 recipes 下的相对路径
        CHECK_FALSE(QDir::cleanPath(f).startsWith(QDir::cleanPath(strRecipes)));
    }
    // 20261011 ZJH 版本指纹：没有派生的 .ncm（产线就地重训会重写它，指纹会漂）
    vision::TemplateVersionStore store(strRecipes, QStringLiteral("assets"));
    QVector<vision::TemplateVersion> vec;
    QJsonObject last;
    QString strErr;
    REQUIRE(store.load(QStringLiteral("工位1"), ctl.entries().vecEntries[0].fileKey(), &vec, &last, &strErr));
    REQUIRE(vec.size() == 2);
    for (const vision::TemplateVersion& v : vec) {
        for (const vision::TemplateFileRef& r : v.files) CHECK_FALSE(r.strPath.endsWith(QStringLiteral(".ncm")));
    }
}

TEST_CASE("Q2c 评审 F7 拷给其他品种：先把目的品种原有那份登记成一版，拷完撤得回去") {
    BvCtlRig rig;
    REQUIRE(rig.pCtl->select(rig.eFlat.key()));
    REQUIRE(rig.pCtl->splitByProduct());   // 20261011 ZJH A / B / C 各一份（都训练过、都没有版本）
    REQUIRE(rig.pCtl->current());
    REQUIRE(rig.pCtl->current()->nProduct == 1);
    REQUIRE(rig.pCtl->copyToProducts());   // 20261011 ZJH B → A、C
    rig.pCtl->setProduct(0);
    REQUIRE(rig.pCtl->current());
    REQUIRE(rig.pCtl->current()->nProduct == 0);
    const QVector<TplVersionRow> rows = rig.pCtl->versionRows();
    REQUIRE(rows.size() == 2);   // 20261011 ZJH v1 原有、v2 从品种 B 拷贝
    CHECK(rows[1].strNote.contains(QStringLiteral("原有")));
    CHECK(rows[0].strNote.contains(QStringLiteral("拷贝")));
}

TEST_CASE("Q2c 评审 F8 按品种分开：顶层候补一起拷进每个品种；BV 编辑器钩子没接时拒绝") {
    BvCtlRig rig;
    // 20261011 ZJH 顶层配一个候补 1（另一种外观）
    QVariantMap cand = rig.pEd->flatTemplate(rig.eFlat.strStation, rig.eFlat.strNode);
    cand.insert(QStringLiteral("refImage"), QStringLiteral("assets/mark.png"));
    const QString strCand = QString::fromUtf8(QJsonDocument(QJsonArray{QJsonObject::fromVariantMap(cand)}).toJson(QJsonDocument::Compact));
    QString strErr;
    REQUIRE_MESSAGE(rig.sol.setParam(rig.eFlat.strStation, rig.eFlat.strNode, bvKeyCandidates(), strCand, ctlReg(), &strErr), strErr.toStdString());
    REQUIRE(rig.pCtl->select(rig.eFlat.key()));
    REQUIRE(rig.pCtl->splitByProduct());
    const BvProductSets sets = rig.pEd->productSets(rig.eFlat.strStation, rig.eFlat.strNode);
    REQUIRE(sets.size() == 3);
    for (auto it = sets.cbegin(); it != sets.cend(); ++it) {
        INFO("品种 ", it.key());
        CHECK(it.value().value(bvKeyCandidates()).toArray().size() == 1);   // 20261011 ZJH 候补跟过去了
    }
    // 20261011 ZJH 钩子没接：拒绝，品种表不动
    BvCtlRig rigNoHooks(false);
    REQUIRE(rigNoHooks.pCtl->select(rigNoHooks.eFlat.key()));
    CHECK_FALSE(rigNoHooks.pCtl->splitByProduct());
    CHECK(rigNoHooks.pEd->productSets(rigNoHooks.eFlat.strStation, rigNoHooks.eFlat.strNode).isEmpty());
}

TEST_CASE("Q2c 评审 F9 只给模型文件（复用别处模型）的形状匹配：算训练过；不让新增模板（会让产线一个启用模板都没有）") {
    CtlRig rig;
    QString strErr;
    {
        QFile f(rig.strRecipes + QStringLiteral("/assets/工位1/共享.gshm"));   // 20261011 ZJH 别处训好的模型
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("shared-model");
    }
    REQUIRE(rig.sol.setParam(QStringLiteral("工位1"), QStringLiteral("形状匹配"), QStringLiteral("refImage"), QString(), ctlReg(), &strErr));
    REQUIRE(rig.sol.setParam(QStringLiteral("工位1"), QStringLiteral("形状匹配"), QStringLiteral("modelFile"), QStringLiteral("assets/工位1/共享.gshm"), ctlReg(), &strErr));
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(rig.pCtl->pillOf(rig.strKey) == QStringLiteral("未登记"));   // 20261011 ZJH 训练过、没有版本（原先报「未训练」）
    QStringList lstMsg;
    QObject::connect(rig.pCtl.get(), &TemplatePageController::message, [&lstMsg](const QString& s, int) { lstMsg << s; });
    CHECK_FALSE(rig.pCtl->addTemplate());
    REQUIRE_FALSE(lstMsg.isEmpty());
    CHECK(lstMsg.last().contains(QStringLiteral("模型文件")));
    CHECK(rig.sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("形状匹配"))->params.value(keyTemplates()).toString().isEmpty());
}

TEST_CASE("Q2c 评审 F13 样本没取到 / 有回放图：回测说明里说清楚") {
    {
        CtlRig rig;
        rig.strSampleProblem = QStringLiteral("记录库没开（存储设置里关了写库）");
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitIdle(rig.pCtl.get()));
        const QString strSummary = rig.pCtl->lastBacktest().value(QStringLiteral("summary")).toString();
        INFO(strSummary.toStdString());
        CHECK(strSummary.contains(QStringLiteral("记录库没开")));
    }
    {
        CtlRig rig;
        rig.nReplay = 2;   // 20261011 ZJH 两张样本都是回放 / 仿真图
        REQUIRE(rig.pCtl->select(rig.strKey));
        REQUIRE(waitIdle(rig.pCtl.get()));
        rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
        REQUIRE(rig.pCtl->train());
        REQUIRE(waitIdle(rig.pCtl.get()));
        const QString strSummary = rig.pCtl->lastBacktest().value(QStringLiteral("summary")).toString();
        INFO(strSummary.toStdString());
        CHECK(strSummary.contains(QStringLiteral("回放")));
    }
}

TEST_CASE("Q2c 评审 F15 英文界面下审计与版本说明照旧中文（裁定 P6-g，审计按关键字查不漏）") {
    struct LangGuard {
        ~LangGuard() { quartz::ui::i18n::reset(); }   // 20261011 ZJH 不让后面的用例看到英文
    } guard;
    QString strErr;
    REQUIRE_MESSAGE(quartz::ui::i18n::install(QStringLiteral("en"), &strErr), strErr.toStdString());
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    REQUIRE(rig.pCtl->onlineVersion() == 2);
    CHECK(rig.pAudit->auditLines(QStringLiteral("生效 v2")).size() == 1);
    const QVector<TplVersionRow> rows = rig.pCtl->versionRows();
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].strNote.contains(QStringLiteral("调机重训")));
    CHECK(rows[1].strNote.contains(QStringLiteral("原有")));
}

TEST_CASE("Q2c 评审 F17 模板页写了参数要喊一声（别的参数视图、BV 条跟上）：改查找期参数、训练生效都发 paramsWritten") {
    CtlRig rig;
    REQUIRE(rig.pCtl->select(rig.strKey));
    REQUIRE(waitIdle(rig.pCtl.get()));
    QSignalSpy spy(rig.pCtl.get(), &TemplatePageController::paramsWritten);
    REQUIRE(rig.pCtl->setLive(QStringLiteral("minScore"), 0.62));
    REQUIRE(spy.count() == 1);
    CHECK(spy.at(0).at(0).toString() == QStringLiteral("工位1"));
    CHECK(spy.at(0).at(1).toString() == QStringLiteral("形状匹配"));
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 44, 44));
    REQUIRE(rig.pCtl->train());
    REQUIRE(waitIdle(rig.pCtl.get()));
    CHECK(spy.count() >= 2);   // 20261011 ZJH 生效那一批也喊
    const int nAfterTrain = static_cast<int>(spy.count());   // 20261011 ZJH 撤回之前喊过几次
    REQUIRE(rig.pCtl->revertTo(1));
    REQUIRE(waitSignal(rig.pCtl.get(), &TemplatePageController::revertFinished));
    CHECK(spy.count() > nAfterTrain);   // 20261011 ZJH 撤回写回了参考图等参数，也要喊
}

TEST_CASE("Q2c 评审 F21 模板页能不能接住一个节点：列得出的接得住，列不出的（不认识的节点）接不住") {
    CtlRig rig;
    CHECK(rig.pCtl->canFocus(QStringLiteral("工位1"), QStringLiteral("形状匹配")));
    CHECK_FALSE(rig.pCtl->canFocus(QStringLiteral("工位1"), QStringLiteral("图像源")));     // 20261011 ZJH 不用训练
    CHECK_FALSE(rig.pCtl->canFocus(QStringLiteral("工位1"), QStringLiteral("不存在")));
}

TEST_CASE("Q2c 评审 F23 灰度匹配的角度窗是建模输入：进草稿、训练生效才写") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strRecipes = tmp.path() + QStringLiteral("/recipes");
    CtlAuditCapture audit(tmp.path() + QStringLiteral("/logs"));
    Solution sol = Solution::makeEmpty(QStringLiteral("灰度草稿"));
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    FlowNode ncc;
    ncc.strName = QStringLiteral("灰度");
    ncc.strType = QStringLiteral("NccMatch");
    ncc.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/灰度.ref.png"));
    ncc.params.set(QStringLiteral("modelRoi"), ctlRoi(10, 10, 40, 40));
    st.flow.nodes << src << ncc;
    st.flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("灰度")};
    sol.stations.push_back(st);
    QDir().mkpath(strRecipes + QStringLiteral("/assets/工位1"));
    grayImage(50).WriteImage("png", 0, (strRecipes + QStringLiteral("/assets/工位1/灰度.ref.png")).toStdString().c_str());
    const std::shared_ptr<FakeScript> pS = std::make_shared<FakeScript>();
    TemplatePageHooks h;
    h.fnPermitEdit = []() { return true; };
    h.fnMakeEvaluator = [pS]() { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<FakeEvaluator>(pS)); };
    h.strRecipesDir = strRecipes;
    TemplatePageController ctl(sol, ctlReg(), h);
    ctl.refresh();
    REQUIRE(ctl.select(ctl.entries().vecEntries[0].key()));
    REQUIRE(waitIdle(&ctl));
    const QStringList lstEditable = ctl.draftModelKeys();   // 20261011 ZJH 右栏能进草稿的建模键
    CHECK(lstEditable.contains(QStringLiteral("angleStart")));
    ctl.setDraftModelParam(QStringLiteral("angleStart"), -12.0);
    CHECK(ctl.pillOf(ctl.entries().vecEntries[0].key()) == QStringLiteral("已改未训练"));
    CHECK(sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("灰度"))->params.value(QStringLiteral("angleStart")).toDouble() != doctest::Approx(-12.0));
    REQUIRE(ctl.train());
    REQUIRE(waitIdle(&ctl));
    CHECK(sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("灰度"))->params.value(QStringLiteral("angleStart")).toDouble() == doctest::Approx(-12.0));
}

// 20261011 ZJH Q3-T6 现场改模板（设计 docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md §2.3）：模板制作页精简态的清单只露这个工位
TEST_CASE("Q3-T6 控制器：按工位过滤清单——只列这个工位的条目、选中的被滤掉就清掉、别的工位选不上；清过滤回全部") {
    CtlRig rig;
    StationDef st2;
    st2.strName = QStringLiteral("工位2");
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    FlowNode sm;
    sm.strName = QStringLiteral("定位2");
    sm.strType = QStringLiteral("ShapeMatch");
    st2.flow.nodes << src << sm;
    st2.flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("定位2")};
    rig.sol.stations.push_back(st2);
    rig.pCtl->refresh();
    REQUIRE(rig.pCtl->entries().vecEntries.size() == 2);
    REQUIRE(rig.pCtl->select(rig.strKey));   // 20261011 ZJH 先选中工位1 那一条
    rig.pCtl->setStationFilter(QStringLiteral("工位2"));
    CHECK(rig.pCtl->stationFilter() == QStringLiteral("工位2"));
    REQUIRE(rig.pCtl->entries().vecEntries.size() == 1);
    CHECK(rig.pCtl->entries().vecEntries[0].strStation == QStringLiteral("工位2"));
    CHECK(rig.pCtl->current() == nullptr);                  // 20261011 ZJH 选中的那条被滤掉了
    CHECK_FALSE(rig.pCtl->select(rig.strKey));              // 20261011 ZJH 别的工位的条目选不上
    CHECK_FALSE(rig.pCtl->selectNode(QStringLiteral("工位1"), QStringLiteral("形状匹配")));
    CHECK(rig.pCtl->selectNode(QStringLiteral("工位2"), QStringLiteral("定位2")));
    rig.pCtl->setStationFilter(QString());
    CHECK(rig.pCtl->entries().vecEntries.size() == 2);      // 20261011 ZJH 清过滤：回全部
    CHECK(rig.pCtl->current() != nullptr);                  // 20261011 ZJH 选中的那条还在
}

TEST_CASE("Q3-T6 控制器：只用当前帧（现场改模板）——选中有训练图的条目也看当前帧、换来源不理；关掉回到缺省（有训练图看训练图）") {
    CtlRig rig;
    rig.pCtl->setCurrentFrameOnly(true);
    CHECK(rig.pCtl->currentFrameOnly());
    REQUIRE(rig.pCtl->select(rig.strKey));   // 20261011 ZJH 这一条有训练图（缺省会看训练图）
    CHECK(rig.pCtl->imageSource() == TplImageSource::Current);
    CHECK(rig.pCtl->imageLabel().contains(QStringLiteral("当前帧")));
    rig.pCtl->setImageSource(TplImageSource::Train);   // 20261011 ZJH 换来源：不理
    CHECK(rig.pCtl->imageSource() == TplImageSource::Current);
    rig.pCtl->onRoiDrawn(ctlRoi(12, 12, 42, 42));   // 20261011 ZJH 改框进草稿
    CHECK(rig.pCtl->statusText().contains(QStringLiteral("用当前帧重训")));   // 20261011 ZJH 状态行与精简态的按钮同一个叫法
    rig.pCtl->setCurrentFrameOnly(false);
    REQUIRE(rig.pCtl->select(rig.strKey));
    CHECK(rig.pCtl->imageSource() == TplImageSource::Train);   // 20261011 ZJH 回到缺省
}
